#include "lab-sessions.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace zml {
namespace {

constexpr int directory_flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
constexpr mode_t directory_mode = 0700;
constexpr mode_t record_mode = 0600;
constexpr std::size_t directory_scan_limit = 256;
constexpr std::string_view suffix = ".zml";

class Descriptor {
public:
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor() { if (fd_ >= 0) close(fd_); }
    Descriptor(Descriptor&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Descriptor& operator=(Descriptor&& other) noexcept
    {
        std::swap(fd_, other.fd_);
        return *this;
    }
    int get() const { return fd_; }
    int release() { return std::exchange(fd_, -1); }
    explicit operator bool() const { return fd_ >= 0; }

private:
    int fd_;
};

bool private_owned(const struct stat& info)
{
    return info.st_uid == geteuid() && (info.st_mode & 0077) == 0;
}

Descriptor directory(const std::filesystem::path& path, bool make, bool& missing)
{
    if (!path.is_absolute() || path.native().size() > 4096 || path == "/") return Descriptor(-1);
    const auto relative = path.relative_path();
    for (const auto& part : relative) {
        if (part == "." || part == ".." || part.native().find('\0') != std::string::npos) return Descriptor(-1);
    }

    Descriptor parent(open("/", directory_flags));
    if (!parent) return parent;
    for (const auto& part : relative) {
        if (part.empty()) continue;
        bool created = false;
        Descriptor next(openat(parent.get(), part.c_str(), directory_flags));
        if (!next && errno == ENOENT && make) {
            created = mkdirat(parent.get(), part.c_str(), directory_mode) == 0;
            if (!created && errno != EEXIST) return Descriptor(-1);
            next = Descriptor(openat(parent.get(), part.c_str(), directory_flags));
        }
        if (!next) {
            missing = errno == ENOENT;
            return next;
        }
        if (created) {
            // Fail closed if umask stripped owner access. Never chmod a path-based directory.
            struct stat info{};
            if (fstat(next.get(), &info) != 0 || info.st_uid != geteuid() ||
                (info.st_mode & 0777) != directory_mode || fsync(parent.get()) != 0) {
                return Descriptor(-1);
            }
        }
        parent = std::move(next);
    }
    struct stat info{};
    if (fstat(parent.get(), &info) != 0 || !private_owned(info)) return Descriptor(-1);
    return parent;
}

std::string filename(std::string_view id)
{
    return std::string(id) + std::string(suffix);
}

SessionResult read_record(int root, std::string_view id, LabSession& session)
{
    const auto name = filename(id);
    // Pin the inode without opening it for I/O. Only reopen the verified regular
    // file through our own descriptor, so a concurrent path swap cannot open a device.
    Descriptor pinned(openat(root, name.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC));
    if (!pinned) return SessionResult::unavailable;
    struct stat info{};
    if (fstat(pinned.get(), &info) != 0) return SessionResult::unavailable;
    if (!S_ISREG(info.st_mode) || !private_owned(info) || info.st_nlink != 1) return SessionResult::invalid;
    if (info.st_size < 0 || static_cast<std::uintmax_t>(info.st_size) > session_file_limit) {
        return SessionResult::oversized;
    }
    const auto descriptor_path = "/proc/self/fd/" + std::to_string(pinned.get());
    Descriptor file(open(descriptor_path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC));
    if (!file) return SessionResult::unavailable;
    struct stat opened{};
    if (fstat(file.get(), &opened) != 0 || !S_ISREG(opened.st_mode) || !private_owned(opened) ||
        opened.st_nlink != 1 || opened.st_dev != info.st_dev || opened.st_ino != info.st_ino) {
        return SessionResult::invalid;
    }
    std::array<char, session_file_limit + 1> bytes;
    std::size_t size = 0;
    while (size < bytes.size()) {
        const auto count = read(file.get(), bytes.data() + size, bytes.size() - size);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) return SessionResult::unavailable;
        if (count == 0) break;
        size += static_cast<std::size_t>(count);
    }
    const auto result = decode_session({bytes.data(), size}, session);
    return result == SessionResult::ok && session.id != id ? SessionResult::invalid : result;
}

SessionInventory enumerate(int root)
{
    SessionInventory result;
    Descriptor fd(openat(root, ".", directory_flags));
    DIR* stream = fd ? fdopendir(fd.get()) : nullptr;
    if (!stream) {
        result.unavailable = true;
        return result;
    }
    fd.release();
    std::size_t seen = 0;
    for (;;) {
        errno = 0;
        const auto* entry = readdir(stream);
        if (!entry) {
            result.unavailable = errno != 0;
            break;
        }
        if (++seen > directory_scan_limit) {
            result.limited = true;
            break;
        }
        const std::string_view name = entry->d_name;
        if (name.size() != 32 + suffix.size() || name.substr(32) != suffix ||
            !valid_session_id(name.substr(0, 32))) continue;

        if (result.records.size() + result.skipped == session_count_limit) {
            result.limited = true;
            break;
        }
        LabSession session;
        if (read_record(root, name.substr(0, 32), session) == SessionResult::ok) {
            result.records.push_back(std::move(session));
        } else {
            ++result.skipped;
        }
    }
    closedir(stream);
    std::sort(result.records.begin(), result.records.end(), [](const auto& a, const auto& b) {
        return a.name != b.name ? a.name < b.name : a.id < b.id;
    });
    return result;
}

bool same_record(int root, const LabSession& expected)
{
    LabSession actual;
    if (read_record(root, expected.id, actual) != SessionResult::ok) return false;
    const auto encoded = encode_session(actual);
    return encoded && encoded == encode_session(expected);
}

bool write_all(int fd, std::string_view bytes)
{
    while (!bytes.empty()) {
        const auto count = write(fd, bytes.data(), bytes.size());
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        bytes.remove_prefix(static_cast<std::size_t>(count));
    }
    return true;
}

SessionResult publish(int root, const std::string& name, std::string_view bytes, bool create)
{
    const auto id = new_session_id();
    if (id.empty()) return SessionResult::failed;
    const auto temporary = "." + id + ".tmp";
    Descriptor fd(openat(root, temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                         record_mode));
    if (!fd) return SessionResult::failed;
    struct stat info{};
    const bool ready = fchmod(fd.get(), record_mode) == 0 && fstat(fd.get(), &info) == 0 &&
                       S_ISREG(info.st_mode) && info.st_uid == geteuid() && info.st_nlink == 1 &&
                       (info.st_mode & 07777) == record_mode &&
                       write_all(fd.get(), bytes) && fsync(fd.get()) == 0;
    const bool closed = close(fd.release()) == 0;
    if (!ready || !closed) {
        unlinkat(root, temporary.c_str(), 0);
        return SessionResult::failed;
    }

    const int changed = create ? renameat2(root, temporary.c_str(), root, name.c_str(), RENAME_NOREPLACE) :
                                 renameat(root, temporary.c_str(), root, name.c_str());
    if (changed != 0) {
        const bool collision = errno == EEXIST;
        unlinkat(root, temporary.c_str(), 0);
        return collision ? SessionResult::conflict : SessionResult::failed;
    }
    return fsync(root) == 0 ? SessionResult::ok : SessionResult::uncertain;
}

SessionResult save(const std::filesystem::path& path, const LabSession& desired, const LabSession* original)
{
    const auto bytes = encode_session(desired);
    if (!bytes || (original && desired.id != original->id)) return SessionResult::invalid;
    bool missing = false;
    auto root = directory(path, original == nullptr, missing);
    if (!root || flock(root.get(), LOCK_EX | LOCK_NB) != 0) return SessionResult::unavailable;
    if (original) {
        if (!same_record(root.get(), *original)) return SessionResult::conflict;
        if (bytes == encode_session(*original)) return SessionResult::unchanged;
    }
    const auto inventory = enumerate(root.get());
    if (inventory.unavailable) return SessionResult::unavailable;
    if (inventory.limited || (!original && inventory.records.size() + inventory.skipped == session_count_limit)) {
        return SessionResult::limit;
    }
    for (const auto& session : inventory.records) {
        if (session.id != desired.id && session.name == desired.name) return SessionResult::name_taken;
    }
    return publish(root.get(), filename(desired.id), *bytes, original == nullptr);
}

} // namespace

std::filesystem::path user_sessions_path()
{
    const char* data = std::getenv("XDG_DATA_HOME");
    if (data && data[0] == '/') return std::filesystem::path(data) / "zero-module-lab/sessions";
    const char* home = std::getenv("HOME");
    if (home && home[0] == '/') return std::filesystem::path(home) / ".local/share/zero-module-lab/sessions";
    return {};
}

SessionStore::SessionStore(std::filesystem::path directory) : directory_(std::move(directory)) {}

SessionInventory SessionStore::load() const
{
    bool missing = false;
    auto root = directory(directory_, false, missing);
    if (root && flock(root.get(), LOCK_SH | LOCK_NB) == 0) return enumerate(root.get());
    SessionInventory result;
    result.unavailable = !missing;
    return result;
}

SessionResult SessionStore::create(const LabSession& session) const
{
    return save(directory_, session, nullptr);
}

SessionResult SessionStore::rename(const LabSession& original, std::string_view name) const
{
    auto updated = original;
    updated.name = name;
    return update(original, updated);
}

SessionResult SessionStore::update(const LabSession& original, const LabSession& desired) const
{
    return save(directory_, desired, &original);
}

SessionResult SessionStore::remove(const LabSession& original) const
{
    if (!valid_session_id(original.id)) return SessionResult::invalid;
    bool missing = false;
    auto root = directory(directory_, false, missing);
    if (!root || flock(root.get(), LOCK_EX | LOCK_NB) != 0) return SessionResult::unavailable;
    if (!same_record(root.get(), original)) return SessionResult::conflict;
    if (unlinkat(root.get(), filename(original.id).c_str(), 0) != 0) return SessionResult::failed;
    return fsync(root.get()) == 0 ? SessionResult::ok : SessionResult::uncertain;
}

SessionResult SessionStore::sync() const
{
    bool missing = false;
    auto root = directory(directory_, false, missing);
    if (!root || flock(root.get(), LOCK_EX | LOCK_NB) != 0) return SessionResult::uncertain;
    return fsync(root.get()) == 0 ? SessionResult::ok : SessionResult::uncertain;
}

} // namespace zml

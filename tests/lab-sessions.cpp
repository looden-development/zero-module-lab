#include "app.hpp"
#include "evdev-keymap.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace {

enum class StorageFault { none, chmod_error, chmod_ignored, file_sync, directory_sync };
StorageFault storage_fault = StorageFault::none;

} // namespace

// Inject only in this test executable. The application links the real syscalls.
extern "C" int __real_fchmod(int fd, mode_t mode);
extern "C" int __real_fsync(int fd);

extern "C" int __wrap_fchmod(int fd, mode_t mode)
{
    if (storage_fault == StorageFault::chmod_error || storage_fault == StorageFault::chmod_ignored) {
        const auto fault = std::exchange(storage_fault, StorageFault::none);
        if (fault == StorageFault::chmod_ignored) return 0;
        errno = EPERM;
        return -1;
    }
    return __real_fchmod(fd, mode);
}

extern "C" int __wrap_fsync(int fd)
{
    if (storage_fault == StorageFault::file_sync || storage_fault == StorageFault::directory_sync) {
        struct stat info{};
        if (fstat(fd, &info) == 0 &&
            (storage_fault == StorageFault::file_sync ? S_ISREG(info.st_mode) : S_ISDIR(info.st_mode))) {
            storage_fault = StorageFault::none;
            errno = EIO;
            return -1;
        }
    }
    return __real_fsync(fd);
}

namespace {

using namespace zml;
namespace fs = std::filesystem;

void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct TempDirectory {
    TempDirectory()
    {
        auto name = (fs::temp_directory_path() / "zml-sessions-XXXXXX").string();
        check(mkdtemp(name.data()) != nullptr, "Could not create temporary directory");
        path = name;
    }
    ~TempDirectory()
    {
        std::error_code error;
        fs::remove_all(path, error);
    }

    fs::path path;
};

std::string read(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

void write(const fs::path& path, const std::string& data, mode_t mode = 0600)
{
    std::ofstream(path, std::ios::binary) << data;
    check(chmod(path.c_str(), mode) == 0, "Fixture file permissions");
}

std::string id(char ch) { return std::string(32, ch); }

struct ScopedUmask {
    explicit ScopedUmask(mode_t mask) : original(umask(mask)) {}
    ~ScopedUmask() { umask(original); }
    const mode_t original;
};

struct stat properties(const fs::path& path)
{
    struct stat info{};
    check(stat(path.c_str(), &info) == 0, "Inspect fixture inode and mode");
    return info;
}

void check_reopen(const fs::path& directory, const LabSession& expected)
{
    const auto path = directory / (expected.id + ".zml");
    check((properties(path).st_mode & 07777) == 0600, "Published record is exactly mode 0600");
    check(encode_session(expected) == read(path), "Owner can reopen the exact published bytes");
    const auto loaded = SessionStore(directory).load();
    check(!loaded.unavailable && loaded.skipped == 0 && loaded.records.size() == 1 &&
          encode_session(loaded.records.front()) == encode_session(expected), "Reopen through a fresh session store");
}

void storage_umask(const fs::path& base)
{
    const LabSession item{id('a'), "First record", {}};
    for (const mode_t mask : {0022, 0077}) {
        const auto directory = base / ("normal-" + std::to_string(mask)) / "sessions";
        const auto result = [&] {
            const ScopedUmask scoped(mask);
            return SessionStore(directory).create(item);
        }();
        check(result == SessionResult::ok, "Umask 0022 and 0077 allow first-time creation");
        check((properties(directory).st_mode & 0777) == 0700, "New session directory is private");
        check_reopen(directory, item);
    }

    const auto directory = base / "existing-private";
    check(mkdir(directory.c_str(), 0700) == 0, "Create an existing private directory for restrictive umask");
    const SessionStore store(directory);
    const auto create = [&] {
        const ScopedUmask scoped(0400);
        return store.create(item);
    }();
    check(create == SessionResult::ok, "Umask 0400 allows creation in existing private storage");
    check_reopen(directory, item);
    const auto rename = [&] {
        const ScopedUmask scoped(0400);
        return store.rename(item, "Renamed record");
    }();
    check(rename == SessionResult::ok, "Umask 0400 allows rename of a readable record");
    check_reopen(directory, {item.id, "Renamed record", {}});
    check((properties(directory).st_mode & 0777) == 0700, "Existing directory mode is untouched");

    // Test owner read, write and search being independently masked out on mkdir.
    for (const mode_t mask : {0400, 0200, 0100}) {
        const auto first = base / ("restricted-" + std::to_string(mask));
        const auto result = [&] {
            const ScopedUmask scoped(mask);
            return SessionStore(first / "sessions").create(item);
        }();
        const auto mode = properties(first).st_mode & 0777;
        // Restore access only in this disposable fixture to inspect its contents.
        check(chmod(first.c_str(), 0700) == 0, "Restore access to disposable fixture");
        check(result == SessionResult::unavailable && mode == (0700 & ~mask) && fs::is_empty(first),
              "Restrictive umask fails first-time storage creation without publishing a record");
    }
}

void choose_detail(App& app, SessionAction action)
{
    check(app.sessions().page() == SessionPage::details, "Navigate saved session actions");
    const auto target = static_cast<int>(action);
    while (app.sessions().action() != target) {
        check(app.dispatch(app.sessions().action() < target ? Key::down : Key::up), "Focus session action");
    }
    check(app.dispatch(Key::enter), "Open session action");
}

void storage_faults(const fs::path& directory)
{
    const SessionStore store(directory);
    const LabSession original{id('a'), "Before", {}};
    check(store.create(original) == SessionResult::ok, "Fault fixture starts with a readable record");
    const auto path = directory / (original.id + ".zml");
    const auto ino = properties(path).st_ino;
    const auto bytes = read(path);

    for (const auto injected : {StorageFault::chmod_error, StorageFault::chmod_ignored}) {
        const auto result = [&] {
            const ScopedUmask scoped(0400);
            storage_fault = injected;
            return store.rename(original, "Permission failure");
        }();
        check(storage_fault == StorageFault::none && result == SessionResult::failed &&
              properties(path).st_ino == ino && read(path) == bytes &&
              std::distance(fs::directory_iterator(directory), fs::directory_iterator()) == 1,
              "Permission setup or verification failure preserves original inode and removes temporary file");
    }

    App app({}, directory);
    app.dispatch(Key::two);
    app.dispatch(Key::down);
    app.dispatch(Key::enter);
    choose_detail(app, SessionAction::rename);
    check(app.accept_text(" after"), "Type unsaved rename");
    storage_fault = StorageFault::file_sync;
    app.dispatch(Key::enter);
    check(storage_fault == StorageFault::none && app.wants_text() && !app.sessions().published() &&
          app.sessions().result() == SessionResult::failed && app.sessions().name() == "Before after" &&
          properties(path).st_ino == ino && read(path) == bytes, "File fsync failure keeps the draft and original");

    storage_fault = StorageFault::directory_sync;
    app.dispatch(Key::enter);
    check(storage_fault == StorageFault::none && app.wants_text() && app.sessions().published() &&
          app.sessions().result() == SessionResult::uncertain && !app.accept_text(" not applied"),
          "Directory fsync failure reports already published with uncertain durability");
    const auto published = properties(path).st_ino;
    check(published != ino, "The rename was published before directory fsync");
    check_reopen(directory, {original.id, "Before after", {}});
    storage_fault = StorageFault::directory_sync;
    app.dispatch(Key::enter);
    check(storage_fault == StorageFault::none && app.sessions().result() == SessionResult::uncertain &&
          properties(path).st_ino == published, "Retry attempts directory fsync without republishing");
    app.dispatch(Key::enter);
    check(app.sessions().page() == SessionPage::details && app.sessions().result() == SessionResult::ok &&
          properties(path).st_ino == published, "Retry only syncs and does not replace the record again");
    check_reopen(directory, {original.id, "Before after", {}});

    choose_detail(app, SessionAction::remove);
    app.dispatch(Key::down);
    storage_fault = StorageFault::directory_sync;
    app.dispatch(Key::enter);
    check(storage_fault == StorageFault::none && app.sessions().published() &&
          app.sessions().result() == SessionResult::uncertain && fs::is_empty(directory),
          "Delete reports uncertain durability after unlink");
    app.dispatch(Key::enter);
    check(app.sessions().page() == SessionPage::list && app.sessions().result() == SessionResult::ok &&
          fs::is_empty(directory), "Delete retry syncs without a second unlink");
}

void format_and_identity()
{
    std::set<std::string_view> types;
    for (const auto& module : modules) {
        check(!module.id.empty() && types.insert(module.id).second, "Stable catalog identifiers are unique");
    }
    check(modules[0].id == "m5stack.env-ii", "ENV-II type ID must remain stable");

    const LabSession original{id('a'), "Weather bench",
        {{id('b'), "m5stack.pahub-2-1", {RouteKind::grove, {}, {}}, true, {1, {}}},
         {id('c'), "m5stack.env-ii", {RouteKind::parent, id('b'), 2}, false, {7, {"\0\xff", 2}}},
         {id('d'), "m5stack.env-ii", {RouteKind::parent, id('b'), 3}, true, {1, {}}}}};
    const auto bytes = encode_session(original);
    LabSession loaded;
    check(bytes && decode_session(*bytes, loaded) == SessionResult::ok &&
          encode_session(loaded) == bytes, "Versioned binary payload and multiple instances round-trip");
    check(loaded.instances[1].configuration.version == 7 &&
          loaded.instances[1].configuration.data == std::string("\0\xff", 2) &&
          !loaded.instances[1].required, "Per-instance configuration remains opaque and optional");
    const auto copy = copy_session(loaded);
    check(copy && copy->id != loaded.id && copy->instances.size() == loaded.instances.size() &&
          copy->instances[1].route.parent_id == copy->instances[0].id &&
          copy->instances[2].route.parent_id == copy->instances[0].id &&
          copy->instances[1].route.channel == 2 &&
          copy->instances[1].configuration.data == loaded.instances[1].configuration.data,
          "Copy retains route relationships and configuration");
    for (const auto& item : copy->instances) {
        for (const auto& before : loaded.instances) {
            check(item.id != before.id, "Copy instance identities are independent");
        }
    }

    check(decode_session("ZML-SESSION 2\n", loaded) == SessionResult::unsupported, "Unsupported version");
    check(decode_session(bytes->substr(0, bytes->size() - 2), loaded) == SessionResult::invalid,
          "Reject truncated files");
    check(decode_session(*bytes + "\n", loaded) == SessionResult::invalid, "Reject trailing data");
    check(decode_session(std::string(session_file_limit + 1, 'x'), loaded) == SessionResult::oversized,
          "Reject oversized files");
    check(encode_session(loaded) == bytes, "Failed decode does not modify destination");
    loaded.instances[0].route = {RouteKind::parent, loaded.instances[1].id, {}};
    check(!encode_session(loaded), "Reject route cycle");
    loaded = original;
    loaded.instances[1].configuration.data.assign(session_config_limit + 1, 'x');
    check(!encode_session(loaded), "Reject excessive config");
    check(valid_session_name("Fx 5-6_A") && valid_session_name(std::string(32, 'W')) &&
          !valid_session_name("") && !valid_session_name(" leading") && !valid_session_name("trailing ") &&
          !valid_session_name("bad/path") && !valid_session_name(std::string(33, 'F')),
          "Bound name and reject unsafe characters");
}

void storage(const fs::path& base)
{
    const auto dir = base / "sessions";
    const auto path = dir / (id('a') + ".zml");
    const LabSession session{id('a'), "Bench One", {}};
    const SessionStore store(dir);
    check(store.load().records.empty() && !fs::exists(dir), "Loading missing storage does not create it");
    check(store.create(session) == SessionResult::ok, "Store creates first record");
    struct stat created{}, unchanged{}, parent{};
    check(stat(path.c_str(), &created) == 0 && (created.st_mode & 0777) == 0600 &&
          stat(dir.c_str(), &parent) == 0 && (parent.st_mode & 0777) == 0700,
          "Record and storage permissions are private");
    check(store.create(session) == SessionResult::conflict &&
          store.create({id('b'), session.name, {}}) == SessionResult::name_taken, "Never overwrite on create");
    check(store.rename(session, session.name) == SessionResult::unchanged &&
          stat(path.c_str(), &unchanged) == 0 && created.st_ino == unchanged.st_ino,
          "Unchanged edits do not rewrite");
    const auto old = read(path);
    const int lock = open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    check(lock >= 0 && flock(lock, LOCK_EX | LOCK_NB) == 0, "Fixture holds writer lock");
    check(store.rename(session, "Conflict") == SessionResult::unavailable && read(path) == old,
          "Failed save preserves original record");
    check(close(lock) == 0, "Fixture releases writer lock");
    check(store.rename(session, "Renamed") == SessionResult::ok && fs::exists(path),
          "Renaming changes content, not identity or filename");
    const auto restarted = SessionStore(dir).load();
    check(restarted.records.size() == 1 && restarted.records[0].id == session.id &&
          restarted.records[0].name == "Renamed", "Reopen persisted record");
    check(store.remove(session) == SessionResult::conflict, "Stale edit cannot delete newer record");

    write(dir / (id('b') + ".zml"), "ZML-SESSION 2\n");
    write(dir / (id('c') + ".zml"), "ZML-SESSION 1\n" + id('c'));
    write(dir / (id('d') + ".zml"), std::string(session_file_limit + 1, 'x'));
    write(dir / (id('e') + ".zml"), *encode_session({id('e'), "Not private", {}}), 0644);
    fs::create_symlink(path, dir / (id('f') + ".zml"));
    fs::create_hard_link(path, dir / (id('1') + ".zml"));
    check(mkfifo((dir / (id('2') + ".zml")).c_str(), 0600) == 0, "Fixture FIFO");
    fs::create_directory(dir / (id('3') + ".zml"));
    const auto damaged = store.load();
    check(damaged.skipped == 9 && damaged.records.empty(), "Skip unsafe and invalid records without I/O on special files");
    fs::remove(dir / (id('1') + ".zml"));
    check(store.create({id('b'), "No overwrite", {}}) == SessionResult::conflict &&
          read(dir / (id('b') + ".zml")) == "ZML-SESSION 2\n", "Unsupported file is preserved");
    fs::create_directory_symlink(dir, base / "linked");
    check(SessionStore(base / "linked").load().unavailable &&
          SessionStore(base / "linked" / "child").create(session) == SessionResult::unavailable,
          "Reject storage and ancestor symlinks");
    check(SessionStore(base / "x/../escape").create(session) == SessionResult::unavailable,
          "Reject traversal components");
    check(store.remove(restarted.records[0]) == SessionResult::ok && !fs::exists(path), "Confirmed record removal");
}

void inventory_limit(const fs::path& base)
{
    const auto dir = base / "limit";
    const SessionStore store(dir);
    check(store.create({id('a'), "First", {}}) == SessionResult::ok, "Create bounded test directory");
    for (std::size_t n = 0; n < session_count_limit - 1; ++n) {
        char name[64];
        std::snprintf(name, sizeof name, "%032zx.zml", n);
        write(dir / name, "bad");
    }
    check(store.load().skipped == session_count_limit - 1 &&
          store.create({id('b'), "At limit", {}}) == SessionResult::limit, "Record cap includes unreadable entries");
    for (unsigned n = 0; n < 257; ++n) write(dir / ("other-" + std::to_string(n)), {});
    check(store.load().limited, "Non-record input cannot make scan unbounded");
}

void xdg(const fs::path& root)
{
    setenv("HOME", root.c_str(), 1);
    setenv("XDG_DATA_HOME", "relative/path", 1);
    check(user_sessions_path() == root / ".local/share/zero-module-lab/sessions", "XDG ignores relative path");
    setenv("XDG_DATA_HOME", (root / "xdg").c_str(), 1);
    check(user_sessions_path() == root / "xdg/zero-module-lab/sessions", "Use absolute XDG data home");
    setenv("XDG_DATA_HOME", "", 1);
    check(user_sessions_path() == root / ".local/share/zero-module-lab/sessions", "Empty XDG uses HOME fallback");
}

void workflows(const fs::path& directory)
{
    App app({}, directory);
    check(!app.accept_text("ignored"), "Text outside an editor is ignored");
    app.dispatch(Key::two);
    app.dispatch(Key::enter);
    check(app.wants_text() && !app.dispatch(Key::six) && !app.dispatch(Key::down) &&
          app.accept_text("unsaved"), "Editing isolates navigation");
    app.dispatch(Key::back);
    check(!fs::exists(directory) && app.sessions().page() == SessionPage::list, "Cancel before first save");
    app.dispatch(Key::enter);
    app.dispatch(Key::enter);
    check(app.sessions().result() == SessionResult::invalid && app.wants_text(), "Invalid name keeps editor");
    check(app.accept_text(std::string(33, 'W')) && app.sessions().name().size() == 32 &&
          !app.accept_text("extra"), "Editor bounds size");
    app.dispatch(Key::back);
    app.dispatch(Key::enter);
    app.accept_text("FxZc WASD 561-_");
    app.dispatch(Key::backspace);
    app.dispatch(Key::enter);
    check(app.sessions().page() == SessionPage::details && app.sessions().selected()->instances.empty() &&
          app.sessions().selected()->name == "FxZc WASD 561-", "Save empty template and reopen details");
    const auto original = app.sessions().selected()->id;

    App restarted({}, directory);
    restarted.dispatch(Key::two);
    restarted.dispatch(Key::down);
    restarted.dispatch(Key::enter);
    check(restarted.sessions().selected()->id == original, "New App loads saved record");
    choose_detail(restarted, SessionAction::rename);
    restarted.accept_text(" abandoned");
    restarted.dispatch(Key::back);
    check(restarted.sessions().selected()->name == "FxZc WASD 561-", "Rename cancellation keeps original");
    choose_detail(restarted, SessionAction::rename);
    restarted.accept_text(" renamed");
    restarted.dispatch(Key::enter);
    check(restarted.sessions().selected()->id == original &&
          restarted.sessions().selected()->name == "FxZc WASD 561- renamed", "Rename keeps ID");
    choose_detail(restarted, SessionAction::duplicate);
    check(restarted.sessions().edit() == SessionEdit::duplicate, "Explicit duplicate editor");
    restarted.dispatch(Key::enter);
    const auto copy = restarted.sessions().selected()->id;
    check(copy != original && SessionStore(directory).load().records.size() == 2, "Duplicate creates independent record");
    choose_detail(restarted, SessionAction::remove);
    check(restarted.sessions().page() == SessionPage::delete_confirm, "Delete requires confirmation");
    restarted.dispatch(Key::enter);
    check(restarted.sessions().page() == SessionPage::details && SessionStore(directory).load().records.size() == 2,
          "Default cancellation leaves the copy intact");
    choose_detail(restarted, SessionAction::remove);
    restarted.dispatch(Key::down);
    restarted.dispatch(Key::enter);
    const auto remaining = SessionStore(directory).load();
    check(restarted.sessions().page() == SessionPage::list && remaining.records.size() == 1 &&
          remaining.records[0].id == original, "Explicit delete keeps original");
}

void evdev_editor(const fs::path& directory)
{
    const auto vendor_map = directory / "vendor.map";
    constexpr char fixture[] = "# Sample of the observed vendor keymap format\n\n"
        "keycode 26 = exclam\nkeycode 70 = underscore # native Sym code\n"
        "keycode 71 = minus\nkeycode 74 = bracketleft\n\tkeycode 89 = bar\n";
    std::ofstream(vendor_map) << fixture;
    EvdevTextKeys keys(vendor_map.c_str());
    check(!keys.error(), "Vendor mapping and XKB initialize");
    check(keys.update(70, 1) == "_" && keys.update(71, 1) == "-" && keys.update(74, 1) == "[" &&
          keys.update(74, 2) == "[" && keys.update(74, 0).empty(), "Native symbol codes win over XKB meanings");
    check(keys.update(KEY_F, 1) == "f" && keys.update(KEY_6, 1) == "6" &&
          keys.update(KEY_SPACE, 1) == " " && keys.update(KEY_6, 0).empty(),
          "XKB interprets letters, digits and space on press only");
    check(keys.update(42, 1).empty() && keys.update(KEY_W, 1) == "W" &&
          keys.update(KEY_SPACE, 1) == " " && keys.update(KEY_5, 1) == "%" &&
          keys.update(71, 1) == "-", "Native Shift events go to XKB, not vendor overrides");
    check(keys.update(42, 0).empty() && keys.update(KEY_W, 1) == "w",
          "Native Shift release restores unshifted text");
    keys.update(42, 1);
    keys.reset_state();
    check(keys.update(KEY_W, 1) == "w" && keys.update(74, 1) == "[",
          "Reset after event loss clears XKB state but retains the vendor map");
    check(keys.update(383, 1).empty() && keys.update(389, 1).empty() && keys.update(105, 1).empty(),
          "Native Sym, Fn and Fn-layer Left events are not text");
    check(keys.update(26, 1) == "!" && keys.update(89, 1) == "|",
          "Unsupported name symbols retain their actual character meanings");

    App app({});
    check(handle_evdev_key(app, keys, KEY_2, 1) && handle_evdev_key(app, keys, KEY_ENTER, 1) &&
          app.wants_text(), "Evdev shortcut 2 opens the session name editor through New session");
    for (const auto code : {KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6}) {
        check(handle_evdev_key(app, keys, code, 1) && !handle_evdev_key(app, keys, code, 0) &&
              app.wants_text(), "Evdev digits type once rather than navigate or exit");
    }
    check(app.sessions().name() == "123456", "Evdev preserves all six digits as text");
    for (const auto code : {KEY_F, KEY_X, KEY_Z, KEY_C, KEY_W, KEY_A, KEY_S, KEY_D}) {
        check(handle_evdev_key(app, keys, code, 1) && app.wants_text(), "Navigation letters type in the editor");
    }
    check(handle_evdev_key(app, keys, 70, 1) && handle_evdev_key(app, keys, 71, 1) &&
          app.sessions().name() == "123456fxzcwasd_-", "Native allowed symbols are inserted as-is");
    constexpr unsigned no_text[]{26, 74, 89, KEY_LEFT, 383, 389, KEY_UP, KEY_DOWN, KEY_RIGHT};
    for (const auto code : no_text) {
        check(!handle_evdev_key(app, keys, code, 1) && app.wants_text(), "Reject non-text or unsupported input");
    }
    check(app.sessions().name() == "123456fxzcwasd_-", "Unsupported input does not change the draft");
    check(handle_evdev_key(app, keys, KEY_BACKSPACE, 1) && app.wants_text() &&
          app.sessions().name() == "123456fxzcwasd_" &&
          handle_evdev_key(app, keys, KEY_BACKSPACE, 2) && app.wants_text() &&
          app.sessions().name() == "123456fxzcwasd" &&
          !handle_evdev_key(app, keys, KEY_BACKSPACE, 0), "Evdev Backspace deletes and repeats only as text editing");
    check(handle_evdev_key(app, keys, KEY_ESC, 1) && handle_evdev_key(app, keys, KEY_ESC, 1) &&
          app.screen() == Screen::home && !handle_evdev_key(app, keys, KEY_BACKSPACE, 1) &&
          handle_evdev_key(app, keys, KEY_6, 1) && app.screen() == Screen::exit,
          "Evdev shortcut 6 exits only after leaving the editor and returning Home");

    App backspace({});
    check(handle_evdev_key(backspace, keys, KEY_1, 1) && handle_evdev_key(backspace, keys, KEY_ENTER, 1) &&
          backspace.screen() == Screen::details && handle_evdev_key(backspace, keys, KEY_BACKSPACE, 1) &&
          backspace.screen() == Screen::catalog && !handle_evdev_key(backspace, keys, KEY_BACKSPACE, 2) &&
          !handle_evdev_key(backspace, keys, KEY_BACKSPACE, 0) && backspace.screen() == Screen::catalog &&
          handle_evdev_key(backspace, keys, KEY_BACKSPACE, 1) && backspace.screen() == Screen::home,
          "Evdev Backspace moves back once per press, not on repeat or release");

    EvdevTextKeys missing((directory / "missing.map").c_str());
    check(missing.error() && missing.update(74, 1).empty(), "Missing map is reported without a punctuation fallback");
    for (const auto bad_lines : {"keycode 75 = invalid_name\n", "keycode 74 = minus\n",
                                 "keycode 7000 = equal\n", "broken line\n"}) {
        std::ofstream(vendor_map) << fixture << bad_lines;
        EvdevTextKeys invalid(vendor_map.c_str());
        check(invalid.error() && invalid.update(70, 1).empty() && invalid.update(KEY_W, 1).empty(),
              "An invalid vendor map cannot partially decode text");
    }
    std::ofstream(vendor_map) << "keycode 70 = underscore\nkeycode 71 = minus\nkeycode 74 = minus\n";
    EvdevTextKeys wrong(vendor_map.c_str());
    check(wrong.error() && wrong.update(74, 1).empty(), "Unexpected vendor symbol for 74 is rejected");
    std::ofstream(vendor_map) << "keycode 70 = underscore\nkeycode 71 = minus\n";
    EvdevTextKeys incomplete(vendor_map.c_str());
    check(incomplete.error() && incomplete.update(74, 1).empty(), "Missing 74 cannot fall through to keypad minus");
    App navigation({});
    check(handle_evdev_key(navigation, missing, KEY_2, 1) &&
          handle_evdev_key(navigation, missing, KEY_ENTER, 1) && navigation.wants_text() &&
          !handle_evdev_key(navigation, missing, KEY_6, 1) &&
          handle_evdev_key(navigation, missing, KEY_ESC, 1),
          "Navigation and editor cancellation still work without a vendor map");
}

void press(App& app, std::initializer_list<Key> keys)
{
    for (const auto key : keys) check(app.dispatch(key), "Session Builder handled a focused key");
}

void open_builder(App& app)
{
    press(app, {Key::two, Key::down, Key::enter});
    choose_detail(app, SessionAction::setup);
    check(app.sessions().page() == SessionPage::setup && !app.wants_text(), "Open the saved setup, not text entry");
}

void setup_focus(App& app, int row)
{
    check(app.sessions().page() == SessionPage::setup, "Operate on the builder list");
    const int current = app.sessions().setup_row();
    for (int i = std::min(current, row); i < std::max(current, row); ++i) {
        check(app.dispatch(row < current ? Key::up : Key::down), "Navigate builder list");
    }
    check(app.sessions().setup_row() == row, "Target builder row has focus");
}

void add_module(App& app, std::size_t module)
{
    setup_focus(app, 0);
    press(app, {Key::enter});
    check(app.sessions().page() == SessionPage::module_picker, "Add opens catalog picker");
    for (std::size_t i = 0; i < module; ++i) press(app, {Key::down});
    press(app, {Key::enter});
    const auto& item = app.sessions().setup().instances.back();
    check(item.type_id == modules[module].id && item.required && item.route == PlannedRoute{} &&
          valid_session_id(item.id), "Add selected type with a unique ID, Required and Unassigned");
}

void edit_module(App& app, int row, InstanceField field)
{
    setup_focus(app, row);
    press(app, {Key::enter});
    check(app.sessions().page() == SessionPage::instance_editor, "Open selected module editor");
    for (int i = 0; i < static_cast<int>(field); ++i) press(app, {Key::down});
}

void setup_save(App& app)
{
    setup_focus(app, static_cast<int>(app.sessions().setup().instances.size()) + 1);
    press(app, {Key::enter});
}

void builder_back_navigation(const fs::path& directory)
{
    const LabSession original{id('a'), "Back navigation", {}};
    check(SessionStore(directory).create(original) == SessionResult::ok, "Seed a template for back navigation");
    for (const auto key : {Key::back, Key::backspace}) {
        App app({}, directory);
        open_builder(app);
        add_module(app, 0);
        const auto draft = app.sessions().setup().instances;
        edit_module(app, 1, InstanceField::remove);
        press(app, {Key::enter, Key::down});
        check(app.sessions().page() == SessionPage::remove_instance_confirm && app.sessions().action() == 1,
              "Focus destructive removal option");
        press(app, {key});
        check(app.sessions().page() == SessionPage::instance_editor && app.sessions().setup().instances == draft,
              "Esc and Backspace cancel removal without modifying the draft");
        press(app, {key, key});
        check(app.sessions().page() == SessionPage::discard_setup_confirm && app.sessions().action() == 0,
              "Esc and Backspace ask before leaving a dirty setup and default to keep editing");
        press(app, {Key::down, key});
        check(app.sessions().page() == SessionPage::setup && app.sessions().setup_dirty() &&
              app.sessions().setup().instances == draft, "Back from the discard dialog preserves the draft");
        check_reopen(directory, original);
    }
}

void builder(const fs::path& directory)
{
    const LabSession original{id('a'), "Builder bench", {}};
    const SessionStore store(directory);
    check(store.create(original) == SessionResult::ok, "Existing v1 empty template opens in builder");
    App app({}, directory);
    open_builder(app);
    setup_focus(app, 0);
    press(app, {Key::enter, Key::down, Key::back});
    check(app.sessions().setup().instances.empty() && !app.sessions().setup_dirty(),
          "Cancelling the picker never adds an instance");
    for (const auto module : {5u, 5u, 0u, 0u, 8u, 11u}) add_module(app, module);
    check(app.sessions().setup_first() > 0 && app.sessions().setup_dirty(), "Instance list scrolls and shows dirty state");
    const auto hub = app.sessions().setup().instances[0].id;
    const auto other_hub = app.sessions().setup().instances[1].id;
    edit_module(app, 1, InstanceField::route);
    press(app, {Key::left});
    check(app.sessions().instance().route == PlannedRoute{RouteKind::parent, other_hub, 0},
          "Hub can be planned as an I2C child of a different hub");
    press(app, {Key::back});
    edit_module(app, 2, InstanceField::route);
    press(app, {Key::left});
    check(app.sessions().instance().route.kind == RouteKind::grove, "Self and descendants are not route options");
    press(app, {Key::back});

    edit_module(app, 3, InstanceField::role);
    press(app, {Key::right, Key::down, Key::right, Key::right, Key::down, Key::left, Key::down, Key::right});
    check(!app.sessions().instance().required &&
          app.sessions().instance().route == PlannedRoute{RouteKind::parent, hub, 5} &&
          instance_graph(app.sessions().instance()) == EnvMetric::humidity, "Optional ENV-II with CH5 and humidity");
    press(app, {Key::up, Key::right});
    check(app.sessions().instance().route.channel == 0, "PaHub numbering wraps between CH0 and CH5");
    press(app, {Key::left, Key::back});
    edit_module(app, 4, InstanceField::route);
    press(app, {Key::left, Key::down, Key::down, Key::left});
    check(app.sessions().instance().required &&
          app.sessions().instance().route == PlannedRoute{RouteKind::parent, other_hub, 0} &&
          instance_graph(app.sessions().instance()) == EnvMetric::pressure, "Second ENV-II has independent settings");
    press(app, {Key::back});
    edit_module(app, 5, InstanceField::route);
    check(!app.dispatch(Key::right) && app.sessions().instance().route.kind == RouteKind::unspecified,
          "SK6812 RGB is not offered as an I2C child or proven direct connection");
    press(app, {Key::back});
    edit_module(app, 6, InstanceField::route);
    press(app, {Key::right});
    check(app.sessions().instance().route.kind == RouteKind::ext, "Cap can be marked EXT as an unverified plan");
    press(app, {Key::back});

    const auto desired = app.sessions().setup();
    check_reopen(directory, original);
    setup_save(app);
    check(app.sessions().page() == SessionPage::details && app.sessions().selected()->id == original.id,
          "Save topology without renaming or changing session identity");
    check_reopen(directory, desired);
    const auto path = directory / (original.id + ".zml");
    const auto saved_inode = properties(path).st_ino;
    press(app, {Key::enter});
    check(app.sessions().setup().instances == desired.instances, "Reopen exact instance identities and configuration");
    edit_module(app, 3, InstanceField::role);
    press(app, {Key::left, Key::right, Key::back});
    check(!app.sessions().setup_dirty(), "Reverting a draft change clears the unsaved indicator");
    setup_save(app);
    check(properties(path).st_ino == saved_inode, "Unchanged setup never replaces the file");

    press(app, {Key::enter});
    edit_module(app, 1, InstanceField::remove);
    press(app, {Key::enter});
    check(app.sessions().page() == SessionPage::remove_instance_confirm && app.sessions().dependent_count() == 1,
          "Remove prompts and reports affected children");
    press(app, {Key::enter});
    check(app.sessions().page() == SessionPage::instance_editor && app.sessions().instance().id == hub,
          "Remove defaults to cancel");
    press(app, {Key::enter, Key::down, Key::enter});
    const auto& left = app.sessions().setup().instances;
    check(left.size() == desired.instances.size() - 1 && left[1].id == desired.instances[2].id &&
          left[1].route == PlannedRoute{} && left[1].configuration == desired.instances[2].configuration &&
          left[2] == desired.instances[3], "Remove only the parent, unassign affected child and keep all other data");
    check_reopen(directory, desired);
    press(app, {Key::back});
    check(app.sessions().page() == SessionPage::discard_setup_confirm, "Dirty setup cannot be left without confirmation");
    press(app, {Key::enter});
    check(app.sessions().page() == SessionPage::setup && app.sessions().setup_dirty(), "Keep editing is default");
    press(app, {Key::back, Key::down, Key::enter});
    check(app.sessions().page() == SessionPage::details && app.sessions().selected()->instances == desired.instances,
          "Explicit discard preserves the saved setup");
    press(app, {Key::enter});
    for (int i = 0; i < 2; ++i) {
        edit_module(app, 5, InstanceField::remove);
        press(app, {Key::enter, Key::down, Key::enter});
    }
    setup_save(app);
    auto smaller = desired;
    smaller.instances.resize(4);
    check_reopen(directory, smaller);
}

void builder_led_plans(const fs::path& directory)
{
    constexpr std::array<std::string_view, 6> types{"m5stack.joystick2", "m5stack.scroll", "m5stack.step16",
        "m5stack.bytebutton", "m5stack.rgb", "m5stack.rgb"};
    LabSession original{id('a'), "LED plans", {}};
    for (std::size_t i = 0; i < types.size(); ++i) {
        original.instances.push_back({id("bcdef2"[i]), std::string(types[i]), {}, true, {}});
    }
    original.instances.push_back({id('8'), "m5stack.rgb", {}, true, {42, "opaque mode"}});
    original.instances.push_back({id('9'), "m5stack.bytebutton", {}, true, {1, "led=future"}});
    original.instances.push_back({id('0'), "future.led", {}, true, {1, "led=blue"}});
    original.instances.push_back({id('1'), "m5stack.dual-button", {}, true, {}});
    check(SessionStore(directory).create(original) == SessionResult::ok, "Seed supported and opaque plans");
    auto expected = original;
    App app({}, directory);
    open_builder(app);
    for (int i = 0; i < 6; ++i) {
        edit_module(app, i + 1, InstanceField::setting);
        check(instance_led_preset(app.sessions().instance()) == 0, "Empty v1 plan defaults to Off");
        press(app, {i == 5 ? Key::left : Key::right});
        expected.instances[i].configuration.data = i == 5 ? "led=amber" : "led=red";
        press(app, {Key::back});
    }
    for (int row = 7; row <= 10; ++row) {
        edit_module(app, row, InstanceField::setting);
        check(!instance_led_preset(app.sessions().instance()) && !app.dispatch(Key::right),
              "Unsupported versions, payloads, and types cannot be overwritten by the LED editor");
        press(app, {Key::back});
    }
    check_reopen(directory, original);
    setup_save(app);
    check_reopen(directory, expected);
    App reopened({}, directory);
    open_builder(reopened);
    edit_module(reopened, 6, InstanceField::setting);
    check(instance_led_preset(reopened.sessions().instance()) == 5 && !reopened.unit_mock(),
          "Reopened plan is per-instance and never creates standalone module activity");
    press(reopened, {Key::right, Key::back});
    setup_save(reopened);
    expected.instances[5].configuration.data.clear();
    check_reopen(directory, expected);
}

void builder_expansion_plans(const fs::path& directory)
{
    const LabSession original{id('a'), "Expansion plans", {
        {id('b'), "m5stack.pahub-2-1", {}, true, {}},
        {id('c'), "m5stack.pahub-2-1", {}, true, {}},
        {id('d'), "m5stack.ext-io2", {}, true, {}},
        {id('e'), "m5stack.flashlight-aw3641", {}, true, {}},
        {id('f'), "m5stack.lora-1262", {}, true, {}},
        {id('1'), "m5stack.pahub-2-1", {}, true, {1, "mask=40"}},
        {id('2'), "m5stack.ext-io2", {}, true, {2, "io=input"}},
        {id('3'), "m5stack.lora-1262", {}, true, {1, "bw=999"}},
        {id('4'), "third-party.expansion", {}, true, {1, "light=flash"}},
        {id('5'), "m5stack.infrared", {}, true, {}},
    }};
    check(SessionStore(directory).create(original) == SessionResult::ok, "Seed expansion configuration fixtures");
    constexpr std::array<std::string_view, 5> payloads{"mask=3f", "mask=01", "io=input", "light=flash", "bw=125"};
    auto expected = original;
    App app({}, directory);
    open_builder(app);
    for (unsigned i = 0; i < payloads.size(); ++i) {
        edit_module(app, i + 1, InstanceField::setting);
        const auto plan = instance_expansion_plan(app.sessions().instance());
        check(plan && plan->value == (i < 2 ? "0x00" : "No plan"), "Read canonical default expansion plans");
        press(app, {i == 0 || i == 3 ? Key::left : Key::right});
        expected.instances[i].configuration.data = payloads[i];
        press(app, {Key::back});
    }
    for (unsigned i = payloads.size(); i < original.instances.size(); ++i) {
        edit_module(app, i + 1, InstanceField::setting);
        check(!instance_expansion_plan(app.sessions().instance()) && !app.dispatch(Key::right),
              "Invalid mask, unknown version or payload, and unsupported types stay opaque");
        press(app, {Key::back});
    }
    check_reopen(directory, original);
    setup_save(app);
    check_reopen(directory, expected);
    App reopened({}, directory);
    open_builder(reopened);
    edit_module(reopened, 1, InstanceField::setting);
    check(instance_expansion_plan(reopened.sessions().instance())->value == "0x3f" && !reopened.unit_mock(),
          "Reopened mask remains offline and distinct from other instance");
    press(reopened, {Key::right, Key::back});
    setup_save(reopened);
    expected.instances[0].configuration.data.clear();
    check_reopen(directory, expected);
}

void builder_limits_and_opaque(const fs::path& directory)
{
    const LabSession original{id('a'), "Imported v1 setup", {
        {id('b'), "m5stack.pahub-2-1", {}, true, {}},
        {id('c'), "m5stack.env-ii", {RouteKind::parent, id('b'), 15}, false, {42, "graph=pressure"}},
        {id('d'), "future.device", {RouteKind::grove, {}, {}}, true, {9, std::string("\0raw", 4)}},
        {id('e'), "m5stack.env-ii", {}, true, {1, "future v1 payload"}},
    }};
    const SessionStore store(directory);
    check(store.create(original) == SessionResult::ok, "Read existing structurally valid legacy routes and payloads");
    App app({}, directory);
    open_builder(app);
    for (const int row : {2, 3, 4}) {
        edit_module(app, row, InstanceField::setting);
        check(!instance_graph(app.sessions().instance()) && !app.dispatch(Key::right) &&
              app.sessions().instance() == original.instances[row - 1], "Unknown settings cannot be overwritten");
        press(app, {Key::back});
    }
    edit_module(app, 2, InstanceField::role);
    check(!app.sessions().supported_plan(), "Out-of-range legacy plan is not presented as supported");
    press(app, {Key::right, Key::back});
    for (std::size_t i = 0; i < modules.size(); ++i) add_module(app, i);
    setup_focus(app, 0);
    check(!app.dispatch(Key::enter) && app.sessions().setup().instances.size() == session_instance_limit,
          "All 12 catalog types are available, but a 17th instance cannot be added");
    const auto desired = app.sessions().setup();
    std::set<std::string> ids;
    for (const auto& item : desired.instances) ids.insert(item.id);
    check(ids.size() == session_instance_limit && desired.instances[1].required &&
          desired.instances[1].configuration == original.instances[1].configuration &&
          desired.instances[1].route == original.instances[1].route &&
          desired.instances[2] == original.instances[2] && desired.instances[3] == original.instances[3],
          "Editing the setup preserves legacy routes, configuration and module identity");
    setup_save(app);
    check_reopen(directory, desired);
    choose_detail(app, SessionAction::duplicate);
    press(app, {Key::enter});
    const auto* copy = app.sessions().selected();
    check(copy && copy->id != desired.id && copy->instances.size() == desired.instances.size(),
          "Duplicate a configured template through the existing workflow");
    for (std::size_t i = 0; i < copy->instances.size(); ++i) {
        check(!ids.count(copy->instances[i].id) && copy->instances[i].configuration == desired.instances[i].configuration,
              "Duplicate remaps IDs and retains all opaque payloads");
    }
    check(copy->instances[1].route.parent_id == copy->instances[0].id && copy->instances[1].route.channel == 15,
          "Duplicate remaps parent reference without rewriting legacy channel");
}

void builder_save_failures(const fs::path& directory)
{
    const LabSession original{id('a'), "Guarded update", {}};
    const SessionStore store(directory);
    check(store.create(original) == SessionResult::ok, "Seed guarded update");
    const auto path = directory / (original.id + ".zml");
    const auto old_inode = properties(path).st_ino;
    auto invalid = original;
    invalid.id = id('b');
    check(store.update(original, invalid) == SessionResult::invalid, "Update cannot change session identity");
    invalid = original;
    invalid.instances.push_back({id('b'), "m5stack.env-ii", {RouteKind::parent, id('c'), 0}, true, {}});
    check(store.update(original, invalid) == SessionResult::invalid, "Reject dangling reference before publication");
    invalid.instances[0].route.parent_id = id('b');
    check(store.update(original, invalid) == SessionResult::invalid, "Reject self-reference before publication");
    invalid.instances[0].route.parent_id = id('c');
    invalid.instances.push_back({id('c'), "m5stack.pahub-2-1", {RouteKind::parent, id('b'), 0}, true, {}});
    check(store.update(original, invalid) == SessionResult::invalid && properties(path).st_ino == old_inode,
          "Reject cycles without replacing the original");

    App app({}, directory);
    open_builder(app);
    add_module(app, 0);
    const auto desired = app.sessions().setup();
    storage_fault = StorageFault::file_sync;
    setup_save(app);
    check(storage_fault == StorageFault::none && app.sessions().result() == SessionResult::failed &&
          app.sessions().setup().instances == desired.instances && !app.sessions().published() &&
          properties(path).st_ino == old_inode, "Pre-publication builder failure retains draft and original inode");
    check_reopen(directory, original);
    {
        const ScopedUmask scoped(0400);
        storage_fault = StorageFault::directory_sync;
        press(app, {Key::enter});
    }
    check(storage_fault == StorageFault::none && app.sessions().result() == SessionResult::uncertain &&
          app.sessions().published() && !app.dispatch(Key::up), "Published builder draft is locked for sync retry");
    check_reopen(directory, desired);
    const auto new_inode = properties(path).st_ino;
    storage_fault = StorageFault::directory_sync;
    press(app, {Key::enter});
    check(storage_fault == StorageFault::none && app.sessions().published() && properties(path).st_ino == new_inode,
          "Failed directory-sync retry performs no second publication");
    press(app, {Key::enter});
    check(app.sessions().page() == SessionPage::details && properties(path).st_ino == new_inode,
          "Successful retry exits without republishing");
    check(store.update(desired, desired) == SessionResult::unchanged &&
          store.update(original, original) == SessionResult::conflict, "Check staleness even for an unchanged draft");

    App stale({}, directory);
    open_builder(stale);
    add_module(stale, 0);
    auto concurrent = desired;
    concurrent.instances[0].required = false;
    check(store.update(desired, concurrent) == SessionResult::ok, "Concurrent same-name update wins");
    setup_save(stale);
    check(stale.sessions().result() == SessionResult::conflict && stale.sessions().setup_dirty() &&
          stale.sessions().setup().instances.size() == 2, "Stale editor retains unsaved edits");
    check_reopen(directory, concurrent);
    press(stale, {Key::back, Key::down, Key::enter});
    check(stale.sessions().selected()->instances == concurrent.instances, "Discard reloads the newer record");
}

} // namespace

int main()
{
    const TempDirectory temp;
    format_and_identity();
    storage(temp.path);
    storage_umask(temp.path);
    storage_faults(temp.path / "faults");
    inventory_limit(temp.path);
    xdg(temp.path);
    workflows(temp.path / "ui");
    evdev_editor(temp.path);
    builder(temp.path / "builder");
    builder_back_navigation(temp.path / "builder-back");
    builder_led_plans(temp.path / "builder-led-plans");
    builder_expansion_plans(temp.path / "builder-expansion-plans");
    builder_limits_and_opaque(temp.path / "builder-opaque");
    builder_save_failures(temp.path / "builder-storage");
}

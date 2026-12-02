#include "bus-metadata.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fcntl.h>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>
#include <utility>

namespace zml {
namespace {

namespace fs = std::filesystem;
constexpr std::string_view i2c_root = "/sys/bus/i2c/devices";
constexpr std::string_view sys_devices = "/sys/devices";
constexpr std::string_view dt_root = "/sys/firmware/devicetree/base";
constexpr std::string_view board_property = "/sys/firmware/devicetree/base/compatible";
constexpr std::size_t directory_limit = 512;
constexpr std::size_t channel_limit = 128;
constexpr std::size_t path_limit = 1024;
constexpr std::size_t text_limit = 256;

bool starts(std::string_view text, std::string_view prefix)
{
    return text.substr(0, prefix.size()) == prefix;
}

bool inside(std::string_view path, std::string_view directory)
{
    return path.size() > directory.size() && starts(path, directory) && path[directory.size()] == '/';
}

std::string_view basename(std::string_view path)
{
    return path.substr(path.find_last_of('/') + 1);
}

std::string child(std::string_view path, std::string_view name)
{
    return std::string(path) + '/' + std::string(name);
}

std::optional<unsigned> number(std::string_view text, int base = 10)
{
    if (text.empty() || text.size() > 10 || (base == 10 && text.size() > 1 && text.front() == '0')) {
        return std::nullopt;
    }
    unsigned value{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, base);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

std::optional<unsigned> suffix(std::string_view name, std::string_view prefix)
{
    return starts(name, prefix) ? number(name.substr(prefix.size())) : std::nullopt;
}

struct ClientKey {
    unsigned bus, code;
};

std::optional<ClientKey> client_key(std::string_view name)
{
    const auto dash = name.find('-');
    if (dash == std::string_view::npos || name.size() - dash != 5) {
        return std::nullopt;
    }
    const auto bus = number(name.substr(0, dash));
    const auto code = number(name.substr(dash + 1), 16);
    return bus && code ? std::optional{ClientKey{*bus, *code}} : std::nullopt;
}

enum class NodeKind { i2c, spi, ama, tty_s, alias };
using NodeKey = std::tuple<NodeKind, unsigned, unsigned>;

std::optional<NodeKey> node_key(std::string_view name)
{
    if (const auto bus = suffix(name, "i2c-")) return NodeKey{NodeKind::i2c, *bus, 0};
    if (const auto tty = suffix(name, "ttyAMA")) return NodeKey{NodeKind::ama, *tty, 0};
    if (const auto tty = suffix(name, "ttyS")) return NodeKey{NodeKind::tty_s, *tty, 0};
    if (name == "serial0" || name == "serial1") return NodeKey{NodeKind::alias, unsigned(name.back() - '0'), 0};
    if (starts(name, "spidev")) {
        const auto dot = name.find('.', 6);
        if (dot != std::string_view::npos) {
            const auto bus = number(name.substr(6, dot - 6));
            const auto cs = number(name.substr(dot + 1));
            if (bus && cs) return NodeKey{NodeKind::spi, *bus, *cs};
        }
    }
    return std::nullopt;
}

MetaState from_error(const std::error_code& error)
{
    if (error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory) {
        return MetaState::missing;
    }
    if (error == std::errc::too_many_symbolic_link_levels) {
        return MetaState::inconsistent;
    }
    return MetaState::unreadable;
}

MetaState from_errno()
{
    return from_error({errno, std::generic_category()});
}

bool printable(std::string_view text)
{
    return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char ch) {
        return ch >= ' ' && ch <= '~';
    });
}

MetaText checked_target(MetaText target, std::string_view directory)
{
    if (target.known() && (!inside(target.value, directory) || !printable(target.value))) {
        return {MetaState::inconsistent, {}};
    }
    return target;
}

MetaText shortened(MetaText target)
{
    if (target.known()) {
        target.value = std::string(basename(target.value));
    }
    return target;
}

MetaText kernel_name(MetadataFs& fs, const std::string& registration)
{
    auto text = fs.read_static(child(registration, "name"));
    if (text.known()) {
        if (!text.value.empty() && text.value.back() == '\n') text.value.pop_back();
        if (!printable(text.value)) return {MetaState::inconsistent, {}};
    }
    return text;
}

bool issue(MetaState state)
{
    return state == MetaState::inconsistent || state == MetaState::unreadable || state == MetaState::limited;
}

bool directory_readable(MetaState state)
{
    return state == MetaState::known || state == MetaState::limited;
}

struct Registration {
    unsigned bus, code;
    std::string entry;
    std::string target;
};

bool registration_order(const Registration& a, const Registration& b)
{
    return std::tie(a.bus, a.code, a.entry) < std::tie(b.bus, b.code, b.entry);
}

MetaNumber mux_channel(MetadataFs& fs, const std::string& mux, const std::string& adapter)
{
    const auto entries = fs.entries(mux, channel_limit);
    if (!directory_readable(entries.state)) return {entries.state, 0};
    MetaNumber channel;
    for (const auto& entry : entries.names) {
        if (!starts(entry, "channel-")) continue;
        const auto index = suffix(entry, "channel-");
        if (!index) return {MetaState::inconsistent, 0};
        const auto target = checked_target(fs.resolve(child(mux, entry), true), sys_devices);
        if (!target.known()) {
            return {target.state == MetaState::unreadable ? target.state : MetaState::inconsistent, 0};
        }
        if (target.value == adapter) {
            if (channel.known()) return {MetaState::inconsistent, 0};
            channel = {MetaState::known, *index};
        }
    }
    return entries.state == MetaState::limited ? MetaNumber{MetaState::limited, 0} : channel;
}

bool topology(MetadataFs& fs, BusAdapter& adapter, const Registration& reg,
              const std::vector<Registration>& buses, const std::vector<Registration>& clients,
              bool& partial)
{
    bool reviewed_route = false;
    const auto parent_device = checked_target(fs.resolve(child(reg.target, "device"), true), sys_devices);
    if (parent_device.known()) {
        const auto parent = std::find_if(buses.begin(), buses.end(), [&](const Registration& candidate) {
            return candidate.target == parent_device.value;
        });
        if (parent != buses.end()) {
            adapter.parent = {MetaState::known, parent->bus};
        } else if (suffix(basename(parent_device.value), "i2c-")) {
            adapter.parent.state = MetaState::inconsistent;
        } else {
            auto of = checked_target(fs.resolve(child(reg.target, "of_node"), true), dt_root);
            if (of.state == MetaState::missing) {
                of = checked_target(fs.resolve(child(parent_device.value, "of_node"), true), dt_root);
            }
            if (of.known()) {
                reviewed_route = of.value == "/sys/firmware/devicetree/base/soc/i2c@7e804000";
                adapter.controller = shortened(std::move(of));
            } else if (of.state == MetaState::missing) {
                adapter.controller = shortened(parent_device);
            } else {
                adapter.controller = std::move(of);
            }
        }
    } else {
        adapter.parent.state = parent_device.state;
    }

    auto mux = checked_target(fs.resolve(child(reg.target, "mux_device"), true), sys_devices);
    if (mux.known()) {
        const auto client = std::find_if(clients.begin(), clients.end(), [&](const Registration& candidate) {
            return candidate.target == mux.value;
        });
        const auto subsystem = fs.resolve(child(mux.value, "subsystem"), true);
        if (client != clients.end()) {
            adapter.mux = shortened(mux);
            if (!adapter.parent.known() || adapter.parent.value != client->bus) {
                adapter.mux.state = MetaState::inconsistent;
            }
        } else if (subsystem.known() && subsystem.value == "/sys/bus/platform") {
            adapter.mux = {MetaState::known, "Platform " + std::string(basename(mux.value))};
        } else {
            adapter.mux = shortened(mux);
            if (issue(subsystem.state) || (subsystem.known() && subsystem.value == "/sys/bus/i2c")) {
                adapter.mux.state = MetaState::inconsistent;
            }
        }
        adapter.channel = mux_channel(fs, mux.value, reg.target);
        if (!adapter.parent.known() || !adapter.channel.known()) partial = true;
    } else {
        adapter.mux.state = mux.state == MetaState::missing && !adapter.parent.known() ?
            MetaState::unsupported : mux.state;
        if (adapter.parent.known()) partial = true;
    }
    partial |= !parent_device.known() || issue(adapter.parent.state) || issue(adapter.controller.state) ||
               issue(adapter.mux.state) || issue(adapter.channel.state);
    return reviewed_route && mux.state == MetaState::missing;
}

bool same_registration(MetadataFs& fs, const Registration& reg)
{
    const auto current = fs.resolve(child(i2c_root, reg.entry), true);
    return current.known() && current.value == reg.target;
}

void validate_parents(BusSnapshot& snapshot)
{
    std::vector<bool> bad(snapshot.adapters.size());
    for (std::size_t i = 0; i < snapshot.adapters.size(); ++i) {
        auto parent = snapshot.adapters[i].parent;
        std::size_t depth = 0;
        while (parent.known()) {
            const auto next = std::find_if(snapshot.adapters.begin(), snapshot.adapters.end(), [&](const BusAdapter& a) {
                return a.number == parent.value;
            });
            if (next == snapshot.adapters.end() || depth++ >= snapshot.adapters.size()) {
                bad[i] = true;
                break;
            }
            parent = next->parent;
        }
    }
    for (std::size_t i = 0; i < bad.size(); ++i) {
        if (bad[i]) {
            snapshot.adapters[i].parent.state = MetaState::inconsistent;
            snapshot.adapters[i].channel.state = MetaState::inconsistent;
            snapshot.i2c_partial = true;
        }
    }
}

bool board_compatible(const MetaText& data)
{
    if (!data.known()) return false;
    std::string_view remaining = data.value;
    bool found = false;
    while (!remaining.empty()) {
        const auto end = remaining.find('\0');
        if (end == 0 || end == std::string_view::npos) return false;
        found |= remaining.substr(0, end) == "raspberrypi,0-compute-module";
        remaining.remove_prefix(end + 1);
    }
    return found;
}

void collect_i2c(MetadataFs& fs, BusSnapshot& snapshot)
{
    const auto entries = fs.entries(std::string(i2c_root), directory_limit);
    snapshot.i2c = entries.state;
    auto& partial = snapshot.i2c_partial;
    partial = entries.state == MetaState::limited;
    if (!directory_readable(entries.state)) return;

    std::vector<Registration> buses, clients;
    for (const auto& entry : entries.names) {
        if (const auto bus = suffix(entry, "i2c-")) {
            buses.push_back({*bus, 0, entry, {}});
        } else if (const auto key = client_key(entry)) {
            clients.push_back({key->bus, key->code, entry, {}});
        } else {
            partial = true;
        }
    }
    const auto resolve_registrations = [&](auto& registrations, std::size_t limit) {
        std::sort(registrations.begin(), registrations.end(), registration_order);
        registrations.erase(std::unique(registrations.begin(), registrations.end(), [&](const auto& a, const auto& b) {
            const bool duplicate = a.bus == b.bus && a.code == b.code;
            partial |= duplicate;
            return duplicate;
        }), registrations.end());
        if (registrations.size() > limit) {
            registrations.resize(limit);
            partial = true;
        }
        for (auto& reg : registrations) {
            auto target = checked_target(fs.resolve(child(i2c_root, reg.entry), true), sys_devices);
            if (!target.known() || basename(target.value) != reg.entry) {
                partial = true;
            } else {
                reg.target = std::move(target.value);
            }
        }
        registrations.erase(std::remove_if(registrations.begin(), registrations.end(), [](const auto& reg) {
            return reg.target.empty();
        }), registrations.end());
    };
    resolve_registrations(buses, bus_adapter_limit);
    resolve_registrations(clients, bus_client_limit);

    const auto compatible = fs.read_static(std::string(board_property));
    const bool cm0 = board_compatible(compatible);
    partial |= issue(compatible.state);
    for (const auto& reg : buses) {
        BusAdapter adapter;
        adapter.number = reg.bus;
        adapter.name = kernel_name(fs, reg.target);
        adapter.node = fs.inspect_node(reg.entry);
        partial |= !adapter.name.known() || issue(adapter.node.state);
        const bool reviewed_route = topology(fs, adapter, reg, buses, clients, partial);
        for (const auto& registration : clients) {
            if (registration.bus != adapter.number) continue;
            auto driver = shortened(checked_target(fs.resolve(child(registration.target, "driver"), true),
                                                   "/sys/bus/i2c/drivers"));
            auto name = kernel_name(fs, registration.target);
            if (!same_registration(fs, registration)) {
                partial = true;
                continue;
            }
            partial |= !name.known() || issue(driver.state) ||
                       address_kind(registration.code) == AddressKind::unsupported;
            adapter.clients.push_back({registration.code, std::move(name), std::move(driver)});
        }
        const auto confirms = [&](unsigned code, std::string_view name) {
            return std::any_of(adapter.clients.begin(), adapter.clients.end(), [&](const BusClient& c) {
                return c.address_code == code && c.name.known() && c.name.value == name;
            });
        };
        adapter.shared_cardputer_bus = cm0 && adapter.number == 1 && reviewed_route &&
            confirms(0x34, "tca8418c") && confirms(0x4f, "m5ioe1");
        if (same_registration(fs, reg)) {
            snapshot.adapters.push_back(std::move(adapter));
        } else {
            partial = true;
        }
    }
    for (const auto& client : clients) {
        partial |= std::none_of(snapshot.adapters.begin(), snapshot.adapters.end(), [&](const BusAdapter& bus) {
            return bus.number == client.bus;
        });
    }
    validate_parents(snapshot);
}

void collect_nodes(MetadataFs& fs, BusSnapshot& snapshot)
{
    const auto entries = fs.entries("/dev", directory_limit);
    snapshot.dev = entries.state;
    snapshot.dev_partial = entries.state == MetaState::limited;
    if (!directory_readable(entries.state)) return;
    std::vector<std::pair<NodeKey, std::string>> names;
    for (const auto& name : entries.names) {
        const auto key = node_key(name);
        if (key && std::get<0>(*key) != NodeKind::i2c) names.emplace_back(*key, name);
        if (!key && (starts(name, "spidev") || starts(name, "ttyAMA") || starts(name, "ttyS"))) {
            snapshot.dev_partial = true;
        }
    }
    std::sort(names.begin(), names.end());
    for (const auto& entry : names) {
        auto& list = std::get<0>(entry.first) == NodeKind::spi ? snapshot.spi : snapshot.uart;
        if (list.size() == bus_node_limit) {
            snapshot.dev_partial = true;
            continue;
        }
        auto node = fs.inspect_node(entry.second);
        snapshot.dev_partial |= node.state != MetaState::known;
        list.push_back(std::move(node));
    }
}

} // namespace

LinuxMetadataFs::LinuxMetadataFs(std::filesystem::path root) : root_(std::move(root)) {}

std::filesystem::path LinuxMetadataFs::local_path(const std::string& path) const
{
    return root_ / std::string_view(path).substr(1);
}

MetaEntries LinuxMetadataFs::entries(const std::string& path, std::size_t limit)
{
    if (path != i2c_root && path != "/dev" && !inside(path, sys_devices)) return {MetaState::inconsistent, {}};
    std::error_code error;
    fs::directory_iterator entry(local_path(path), error), end;
    MetaEntries result{MetaState::known, {}};
    while (!error && entry != end) {
        if (result.names.size() == limit) {
            result.state = MetaState::limited;
            break;
        }
        result.names.push_back(entry->path().filename().string());
        entry.increment(error);
    }
    if (error) result.state = result.names.empty() ? from_error(error) : MetaState::limited;
    return result;
}

MetaText LinuxMetadataFs::resolve(const std::string& path, bool require_link)
{
    const auto full = local_path(path);
    std::error_code error;
    const auto status = fs::symlink_status(full, error);
    if (error || status.type() == fs::file_type::not_found) return {error ? from_error(error) : MetaState::missing, {}};
    if (require_link && !fs::is_symlink(status)) return {MetaState::inconsistent, {}};
    const auto resolved = fs::canonical(full, error);
    if (error) {
        const auto state = from_error(error);
        return {state == MetaState::missing ? MetaState::inconsistent : state, {}};
    }
    if (resolved == root_) return {MetaState::inconsistent, {}};
    const auto relative = resolved.lexically_relative(root_).string();
    if (relative.empty() || starts(relative, "..") || relative.size() >= path_limit) {
        return {MetaState::inconsistent, {}};
    }
    if (!inside(path, "/dev") && !fs::is_directory(resolved, error)) {
        return {error ? from_error(error) : MetaState::inconsistent, {}};
    }
    return {MetaState::known, '/' + relative};
}

MetaText LinuxMetadataFs::read_static(const std::string& path)
{
    if (path != board_property) {
        const auto parent = path.substr(0, path.rfind('/'));
        const auto name = basename(parent);
        if (!inside(path, sys_devices) || basename(path) != "name" ||
            (!suffix(name, "i2c-") && !client_key(name))) return {MetaState::inconsistent, {}};
    }
    const auto file = local_path(path);
    std::error_code canonical_error;
    const auto directory = fs::canonical(file.parent_path(), canonical_error);
    if (canonical_error) return {from_error(canonical_error), {}};
    if (directory != file.parent_path()) return {MetaState::inconsistent, {}};
    struct stat status{};
    if (lstat(file.c_str(), &status) != 0) return {from_errno(), {}};
    if (!S_ISREG(status.st_mode)) return {MetaState::inconsistent, {}};
    const int fd = open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return {from_errno(), {}};
    char buffer[text_limit + 1];
    // Regular kernfs attributes provide their bounded value in one read.
    const auto size = read(fd, buffer, sizeof buffer);
    const auto error = size < 0 ? from_errno() : MetaState::known;
    close(fd);
    if (size < 0) return {error, {}};
    if (static_cast<std::size_t>(size) > text_limit) return {MetaState::limited, {}};
    return {MetaState::known, std::string(buffer, static_cast<std::size_t>(size))};
}

BusNode LinuxMetadataFs::inspect_node(const std::string& name)
{
    BusNode result;
    result.name = name;
    const auto key = node_key(name);
    if (!key) {
        result.state = MetaState::unsupported;
        return result;
    }
    const std::string virtual_path = child("/dev", name);
    auto path = local_path(virtual_path);
    // Only the two serial aliases can be symlinks. Inspect an allowed resolved tty.
    if (std::get<0>(*key) == NodeKind::alias) {
        auto target = resolve(virtual_path, true);
        if (target.known()) {
            const auto tty = basename(target.value);
            if (target.value != child("/dev", tty) || (!suffix(tty, "ttyAMA") && !suffix(tty, "ttyS"))) {
                target = {MetaState::inconsistent, {}};
            }
        }
        result.alias_target = shortened(target);
        if (!target.known()) {
            result.state = target.state;
            return result;
        }
        path = local_path(target.value);
    }

    struct stat original{}, current{};
    if (lstat(path.c_str(), &original) != 0) {
        result.state = from_errno();
        return result;
    }
    if (!S_ISCHR(original.st_mode)) {
        result.state = MetaState::inconsistent;
        return result;
    }
    const auto access = [&](int mode) {
        if (faccessat(AT_FDCWD, path.c_str(), mode, AT_EACCESS | AT_SYMLINK_NOFOLLOW) == 0) {
            return NodeAccess::allowed;
        }
        return errno == EACCES || errno == EPERM || errno == EROFS ? NodeAccess::denied : NodeAccess::unknown;
    };
    const auto can_read = access(R_OK);
    const auto can_write = access(W_OK);
    if (lstat(path.c_str(), &current) != 0) {
        result.state = from_errno();
    } else if (original.st_dev != current.st_dev || original.st_ino != current.st_ino ||
               original.st_rdev != current.st_rdev || !S_ISCHR(current.st_mode)) {
        result.state = MetaState::inconsistent;
    } else {
        if (result.alias_target.known()) {
            const auto checked = resolve(virtual_path, true);
            if (!checked.known() || checked.value != child("/dev", result.alias_target.value)) {
                result.state = MetaState::inconsistent;
                return result;
            }
        }
        result.state = MetaState::known;
        result.read = can_read;
        result.write = can_write;
    }
    return result;
}

BusSnapshot collect_bus_snapshot(MetadataFs& fs)
{
    BusSnapshot snapshot;
    collect_i2c(fs, snapshot);
    collect_nodes(fs, snapshot);
    for (std::size_t i = 0; i < port_controls.size(); ++i) {
        const auto status = checked_target(fs.resolve(child("/sys/class/leds", port_controls[i]), false), sys_devices);
        snapshot.controls[i] = status.state;
        snapshot.ports_partial |= issue(status.state);
    }
    return snapshot;
}

BusSnapshot linux_bus_snapshot()
{
    LinuxMetadataFs fs("/");
    return collect_bus_snapshot(fs);
}

} // namespace zml

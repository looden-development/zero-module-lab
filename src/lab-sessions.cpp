#include "lab-sessions.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cerrno>
#include <sys/random.h>
#include <utility>

namespace zml {
namespace {

constexpr char format_header[] = "ZML-SESSION 1";
constexpr std::array<std::string_view, 4> route_names{"unspecified", "grove", "ext", "parent"};
constexpr char hex_digits[] = "0123456789abcdef";

bool lower_digit(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9');
}

bool hex_digit(char ch)
{
    return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
}

bool valid_type(std::string_view id)
{
    return !id.empty() && id.size() <= 40 && lower_digit(id.front()) &&
           std::all_of(id.begin(), id.end(), [](char ch) { return lower_digit(ch) || ch == '.' || ch == '-'; });
}

std::string hex(std::string_view bytes)
{
    std::string result;
    result.reserve(bytes.size() * 2);
    for (unsigned char ch : bytes) {
        result.push_back(hex_digits[ch >> 4]);
        result.push_back(hex_digits[ch & 15]);
    }
    return result;
}

unsigned from_hex(char ch)
{
    return ch <= '9' ? static_cast<unsigned>(ch - '0') : static_cast<unsigned>(ch - 'a' + 10);
}

bool valid_model(const LabSession& session)
{
    if (!valid_session_id(session.id) || !valid_session_name(session.name) ||
        session.instances.size() > session_instance_limit) return false;

    const auto find = [&](std::string_view id) {
        return std::find_if(session.instances.begin(), session.instances.end(),
                            [&](const auto& entry) { return entry.id == id; });
    };
    for (auto item = session.instances.begin(); item != session.instances.end(); ++item) {
        const auto& route = item->route;
        if (!valid_session_id(item->id) || item->id == session.id || find(item->id) != item ||
            !valid_type(item->type_id) || static_cast<unsigned>(route.kind) >= route_names.size() ||
            item->configuration.version == 0 || item->configuration.data.size() > session_config_limit) {
            return false;
        }
        if (route.kind != RouteKind::parent) {
            if (!route.parent_id.empty() || route.channel) return false;
        } else {
            if (route.channel && *route.channel > 255) return false;
            auto current = item;
            std::size_t depth = 0;
            while (current->route.kind == RouteKind::parent) {
                current = find(current->route.parent_id);
                if (current == session.instances.end() || ++depth >= session.instances.size()) return false;
            }
        }
    }
    return true;
}

template <typename UInt>
bool number(std::string_view field, UInt& value)
{
    if (field.empty() || (field.size() > 1 && field.front() == '0')) return false;
    const auto parsed = std::from_chars(field.data(), field.data() + field.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == field.data() + field.size();
}

bool line(std::string_view& bytes, std::string_view& value)
{
    const auto end = bytes.find('\n');
    if (end == std::string_view::npos) return false;
    value = bytes.substr(0, end);
    bytes.remove_prefix(end + 1);
    return true;
}

bool decode_instance(std::string_view value, LabInstance& instance)
{
    std::array<std::string_view, 8> fields;
    for (auto& field : fields) {
        if (value.empty()) return false;
        const auto split = value.find(' ');
        field = value.substr(0, split);
        value.remove_prefix(split == std::string_view::npos ? value.size() : split + 1);
        if (field.empty() || (split != std::string_view::npos && value.empty())) return false;
    }
    if (!value.empty() || (fields[2] != "required" && fields[2] != "optional")) return false;
    instance.id = fields[0];
    instance.type_id = fields[1];
    instance.required = fields[2] == "required";
    const auto route = std::find(route_names.begin(), route_names.end(), fields[3]);
    if (route == route_names.end()) return false;
    instance.route.kind = static_cast<RouteKind>(route - route_names.begin());
    if (fields[4] != "-") instance.route.parent_id = fields[4];
    if (fields[5] != "-") {
        unsigned channel = 0;
        if (!number(fields[5], channel)) return false;
        instance.route.channel = channel;
    }
    if (!number(fields[6], instance.configuration.version)) return false;
    const auto data = fields[7];
    if (data == "-") return true;
    if (data.size() % 2 != 0 || data.size() > 2 * session_config_limit ||
        !std::all_of(data.begin(), data.end(), hex_digit)) return false;
    for (std::size_t i = 0; i < data.size(); i += 2) {
        instance.configuration.data.push_back(static_cast<char>((from_hex(data[i]) << 4) | from_hex(data[i + 1])));
    }
    return true;
}

} // namespace

bool session_name_char(char ch)
{
    return lower_digit(ch) || (ch >= 'A' && ch <= 'Z') || ch == ' ' || ch == '-' || ch == '_';
}

bool valid_session_name(std::string_view name)
{
    return !name.empty() && name.size() <= session_name_limit && name.front() != ' ' &&
           name.back() != ' ' && std::all_of(name.begin(), name.end(), session_name_char);
}

bool valid_session_id(std::string_view id)
{
    return id.size() == 32 && std::all_of(id.begin(), id.end(), hex_digit);
}

std::string new_session_id()
{
    char bytes[16];
    ssize_t count;
    do { count = getrandom(bytes, sizeof bytes, GRND_NONBLOCK); } while (count < 0 && errno == EINTR);
    return count == static_cast<ssize_t>(sizeof bytes) ? hex({bytes, sizeof bytes}) : std::string{};
}

std::optional<LabSession> copy_session(const LabSession& source)
{
    LabSession copy = source;
    copy.id = new_session_id();
    for (auto& instance : copy.instances) instance.id = new_session_id();
    const auto old_id = [&](std::string_view id) {
        return id == source.id || std::any_of(source.instances.begin(), source.instances.end(),
                                               [id](const auto& entry) { return entry.id == id; });
    };
    if (old_id(copy.id) || std::any_of(copy.instances.begin(), copy.instances.end(),
                                      [&](const auto& entry) { return old_id(entry.id); })) return std::nullopt;
    for (auto& instance : copy.instances) {
        if (instance.route.kind != RouteKind::parent) continue;
        const auto original = std::find_if(source.instances.begin(), source.instances.end(),
            [&](const auto& entry) { return entry.id == instance.route.parent_id; });
        if (original == source.instances.end()) return std::nullopt;
        instance.route.parent_id = copy.instances[original - source.instances.begin()].id;
    }
    return valid_model(copy) ? std::optional{std::move(copy)} : std::nullopt;
}

std::optional<std::string> encode_session(const LabSession& session)
{
    if (!valid_model(session)) return std::nullopt;
    std::string bytes = std::string(format_header) + '\n' + session.id + '\n' + session.name + '\n' +
                        std::to_string(session.instances.size()) + '\n';
    for (const auto& instance : session.instances) {
        const auto& route = instance.route;
        const auto& config = instance.configuration;
        bytes += instance.id + ' ' + instance.type_id + (instance.required ? " required " : " optional ");
        bytes += route_names[static_cast<std::size_t>(route.kind)];
        bytes += ' ';
        bytes += route.parent_id.empty() ? "-" : route.parent_id;
        bytes += ' ';
        bytes += route.channel ? std::to_string(*route.channel) : "-";
        bytes += ' ' + std::to_string(config.version) + ' ';
        bytes += config.data.empty() ? "-" : hex(config.data);
        bytes += '\n';
    }
    bytes += "END\n";
    return bytes.size() <= session_file_limit ? std::optional{std::move(bytes)} : std::nullopt;
}

SessionResult decode_session(std::string_view bytes, LabSession& session)
{
    if (bytes.size() > session_file_limit) return SessionResult::oversized;
    std::string_view value;
    if (!line(bytes, value)) return SessionResult::invalid;
    if (value != format_header) {
        return value.substr(0, 12) == "ZML-SESSION " ? SessionResult::unsupported : SessionResult::invalid;
    }
    LabSession decoded;
    if (!line(bytes, value) || !valid_session_id(value)) return SessionResult::invalid;
    decoded.id = value;
    if (!line(bytes, value) || !valid_session_name(value)) return SessionResult::invalid;
    decoded.name = value;
    unsigned count = 0;
    if (!line(bytes, value) || !number(value, count) || count > session_instance_limit) {
        return SessionResult::invalid;
    }
    for (unsigned index = 0; index < count; ++index) {
        LabInstance instance;
        if (!line(bytes, value) || !decode_instance(value, instance)) return SessionResult::invalid;
        decoded.instances.push_back(std::move(instance));
    }
    if (bytes != "END\n" || !valid_model(decoded)) return SessionResult::invalid;
    session = std::move(decoded);
    return SessionResult::ok;
}

} // namespace zml

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zml {

inline constexpr std::size_t session_name_limit = 32;
inline constexpr std::size_t session_count_limit = 32;
inline constexpr std::size_t session_instance_limit = 16;
inline constexpr std::size_t session_config_limit = 256;
inline constexpr std::size_t session_file_limit = 16 * 1024;

enum class RouteKind { unspecified, grove, ext, parent };

struct PlannedRoute {
    RouteKind kind = RouteKind::unspecified;
    std::string parent_id;
    std::optional<unsigned> channel;

    bool operator==(const PlannedRoute& other) const
    {
        return kind == other.kind && parent_id == other.parent_id && channel == other.channel;
    }
};

struct ModuleConfiguration {
    std::uint32_t version = 1;
    std::string data;

    bool operator==(const ModuleConfiguration& other) const
    {
        return version == other.version && data == other.data;
    }
};

struct LabInstance {
    std::string id;
    std::string type_id;
    PlannedRoute route;
    bool required = true;
    ModuleConfiguration configuration;

    bool operator==(const LabInstance& other) const
    {
        return id == other.id && type_id == other.type_id && route == other.route &&
               required == other.required && configuration == other.configuration;
    }
};

struct LabSession {
    std::string id;
    std::string name;
    std::vector<LabInstance> instances;
};

enum class SessionResult {
    ok, unchanged, invalid, name_taken, limit, unavailable, conflict, failed, uncertain,
    unsupported, oversized
};

bool session_name_char(char ch);
bool valid_session_name(std::string_view name);
bool valid_session_id(std::string_view id);
std::string new_session_id();
std::optional<LabSession> copy_session(const LabSession& source);
std::optional<std::string> encode_session(const LabSession& session);
SessionResult decode_session(std::string_view bytes, LabSession& session);

std::filesystem::path user_sessions_path();

struct SessionInventory {
    std::vector<LabSession> records;
    std::size_t skipped = 0;
    bool limited = false;
    bool unavailable = false;
};

class SessionStore {
public:
    explicit SessionStore(std::filesystem::path directory);

    SessionInventory load() const;
    SessionResult create(const LabSession& session) const;
    SessionResult rename(const LabSession& original, std::string_view name) const;
    SessionResult update(const LabSession& original, const LabSession& desired) const;
    SessionResult remove(const LabSession& original) const;
    SessionResult sync() const;

private:
    std::filesystem::path directory_;
};

} // namespace zml

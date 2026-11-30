#include "app.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace zml {
namespace {

constexpr std::array skin_values{"digital", "industrial", "retro"};
constexpr std::array mode_values{"dark", "light"};

std::string encode(Preferences prefs)
{
    return std::string("skin=") + skin_values[static_cast<int>(prefs.skin)]
           + "\nmode=" + mode_values[static_cast<int>(prefs.mode)] + "\n";
}

} // namespace

std::filesystem::path user_config_path()
{
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] == '/') {
        return std::filesystem::path(xdg) / "zero-module-lab/appearance.conf";
    }
    const char* home = std::getenv("HOME");
    if (home && home[0] == '/') {
        return std::filesystem::path(home) / ".config/zero-module-lab/appearance.conf";
    }
    return {};
}

Preferences load_preferences(const std::filesystem::path& file)
{
    if (file.empty()) {
        return {};
    }
    // Avoid blocking on a FIFO or reading an unbounded file in the user's configuration directory.
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) {
        return {};
    }
    auto* stream = std::fopen(file.c_str(), "rb");
    if (!stream) {
        return {};
    }
    char buffer[96];
    const auto length = std::fread(buffer, 1, sizeof buffer, stream);
    const bool complete = length < sizeof buffer && !std::ferror(stream);
    std::fclose(stream);

    if (complete) {
        const std::string_view contents(buffer, length);
        for (std::size_t skin = 0; skin < skin_values.size(); ++skin) {
            for (std::size_t mode = 0; mode < mode_values.size(); ++mode) {
                const Preferences candidate{static_cast<Skin>(skin), static_cast<Mode>(mode)};
                if (contents == encode(candidate)) {
                    return candidate;
                }
            }
        }
    }
    return {};
}

bool save_preferences(const std::filesystem::path& file, Preferences prefs)
{
    if (file.empty()) {
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) {
        return false;
    }

    const auto contents = encode(prefs);
    auto temporary = file.string() + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) {
        return false;
    }
    const bool written = write(fd, contents.data(), contents.size()) ==
                         static_cast<ssize_t>(contents.size()) && fsync(fd) == 0;
    const bool closed = close(fd) == 0;
    if (written && closed && std::rename(temporary.c_str(), file.c_str()) == 0) {
        return true;
    }
    unlink(temporary.c_str());
    return false;
}

} // namespace zml

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace zml {

inline constexpr int width = 320;
inline constexpr int height = 170;
inline constexpr int catalog_rows = 5;
inline constexpr char version[] = ZML_VERSION;

enum class Skin { digital, industrial, retro };
enum class Mode { dark, light };

struct Preferences {
    Skin skin = Skin::digital;
    Mode mode = Mode::dark;

    bool operator==(Preferences other) const { return skin == other.skin && mode == other.mode; }
};

inline constexpr std::array skin_names{"Digital Lab", "Industrial Instrument", "Retro Terminal"};
inline constexpr std::array mode_names{"Dark", "Light"};

std::filesystem::path user_config_path();
Preferences load_preferences(const std::filesystem::path& file);
bool save_preferences(const std::filesystem::path& file, Preferences prefs);

using Icon = std::array<std::uint16_t, 16>;

struct Module {
    std::string_view name;
    std::string_view description;
    Icon icon;
};

extern const std::array<Module, 12> modules;
inline constexpr std::string_view module_status = "Planned";
inline constexpr std::string_view module_limitation = "Electrical and protocol checks pending.";

enum class Key { none, up, down, left, right, enter, back, one, two, three, four, five };
enum class Screen { home, catalog, details, diagnostics, settings, about, exit };
enum class SaveStatus { none, saved, failed, unchanged };

class App {
public:
    explicit App(std::filesystem::path config);
    bool dispatch(Key key);

    Screen screen() const { return screen_; }
    int home_index() const { return home_; }
    int module_index() const { return module_; }
    int first_module() const { return first_module_; }
    int setting_index() const { return setting_; }
    Preferences appearance() const { return screen_ == Screen::settings ? preview_ : saved_; }
    bool has_preview() const { return !(preview_ == saved_); }
    SaveStatus save_status() const { return save_status_; }

private:
    bool handle_home(Key key);
    bool handle_catalog(Key key);
    bool handle_settings(Key key);

    std::filesystem::path config_;
    Preferences saved_;
    Preferences preview_;
    Screen screen_ = Screen::home;
    SaveStatus save_status_ = SaveStatus::none;
    int home_ = 0;
    int module_ = 0;
    int first_module_ = 0;
    int setting_ = 0;
};

using Frame = std::array<std::uint32_t, width * height>;
void render(const App& app, Frame& frame);
int run_platform(App& app);

} // namespace zml

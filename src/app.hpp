#pragma once

#include "bus-diagnostics.hpp"
#include "envii.hpp"
#include "session-view.hpp"
#include "unit-mock.hpp"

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
    std::string_view id;
    std::string_view name;
    std::string_view description;
    Icon icon;
    ModuleType type = ModuleType::catalog_only;
};

extern const std::array<Module, 12> modules;
const Module* catalog_entry(std::string_view id);
inline constexpr std::string_view module_status = "Planned";
inline constexpr std::string_view module_limitation = "Electrical and protocol checks pending.";

enum class Key { none, up, down, left, right, enter, back, one, two, three, four, five, six, backspace };
enum class Screen { home, catalog, details, sessions, envii, unit_mock, diagnostics, settings, about, exit };
struct HomeItem {
    Screen screen;
    std::string_view label;
};

inline constexpr std::array home_items{
    HomeItem{Screen::catalog, "Modules"},
    HomeItem{Screen::sessions, "Lab Sessions"},
    HomeItem{Screen::diagnostics, "Bus Diagnostics"},
    HomeItem{Screen::settings, "Settings"},
    HomeItem{Screen::about, "About"},
    HomeItem{Screen::exit, "Exit"},
};
inline constexpr std::string_view home_shortcuts = "123456";
static_assert(home_shortcuts.size() == home_items.size());

enum class SaveStatus { none, saved, failed, unchanged };

class App {
public:
    explicit App(std::filesystem::path config,
                 MockEnvTransport::Scenario mock = MockEnvTransport::Scenario::normal,
                 BusProvider fixture = fixture_bus_snapshot,
                 std::filesystem::path sessions = {});
    App(std::filesystem::path config, std::filesystem::path sessions);
    bool wants_text() const
    {
        return screen_ == Screen::sessions && sessions_.page() == SessionPage::editor;
    }
    bool accept_text(std::string_view input) { return wants_text() && sessions_.text(input); }
    const SessionView& sessions() const { return sessions_; }
    bool dispatch(Key key, EnvTime now = EnvClock::now());
    bool tick(EnvTime now = EnvClock::now());
    int wait_ms(EnvTime now = EnvClock::now()) const;
    bool repeats(Key key) const
    {
        if (wants_text()) return key == Key::backspace;
        return key >= Key::up && key <= Key::right &&
               !(screen_ == Screen::diagnostics && key == Key::left);
    }

    Screen screen() const { return screen_; }
    int home_index() const { return home_; }
    int module_index() const { return module_; }
    int first_module() const { return first_module_; }
    int setting_index() const { return setting_; }
    Preferences appearance() const { return screen_ == Screen::settings ? preview_ : saved_; }
    bool has_preview() const { return !(preview_ == saved_); }
    SaveStatus save_status() const { return save_status_; }
    EnvRoute env_route_choice() const { return env_route_choice_; }
    EnvMetric env_metric() const { return env_metric_; }
    const EnvSession& env_session() const { return env_session_; }
    const std::optional<UnitMock>& unit_mock() const { return unit_mock_; }
    const BusView& diagnostics() const { return diagnostics_; }
    void use_device_metadata() { diagnostics_.use_device_metadata(); }
    bool take_bus_request() { return diagnostics_.take_request(); }
    bool complete_bus_request(BusSnapshot snapshot);

private:
    bool handle_home(Key key);
    bool handle_catalog(Key key);
    bool handle_settings(Key key);
    bool handle_env_details(Key key);
    bool handle_env(Key key, EnvTime now);

    std::filesystem::path config_;
    Preferences saved_;
    Preferences preview_;
    Screen screen_ = Screen::home;
    SaveStatus save_status_ = SaveStatus::none;
    int home_ = 0;
    int module_ = 0;
    int first_module_ = 0;
    int setting_ = 0;
    MockEnvTransport env_mock_;
    EnvSession env_session_{env_mock_};
    EnvRoute env_route_choice_ = EnvRoute::mock;
    EnvMetric env_metric_ = EnvMetric::temperature;
    std::optional<UnitMock> unit_mock_;
    BusProvider bus_fixture_;
    BusView diagnostics_;
    SessionView sessions_;
};

using Frame = std::array<std::uint32_t, width * height>;
void render(const App& app, Frame& frame);
int run_platform(App& app);

} // namespace zml

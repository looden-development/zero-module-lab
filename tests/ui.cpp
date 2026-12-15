#include "app.hpp"
#include "evdev-keymap.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <unistd.h>

namespace {

using namespace zml;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void evdev_keymap()
{
    struct Mapping { unsigned code; Key key; };
    constexpr Mapping cases[]{
        {KEY_F, Key::up}, {KEY_W, Key::up}, {KEY_UP, Key::up},
        {KEY_X, Key::down}, {KEY_S, Key::down}, {KEY_DOWN, Key::down},
        {KEY_Z, Key::left}, {KEY_A, Key::left}, {KEY_LEFT, Key::left},
        {KEY_C, Key::right}, {KEY_D, Key::right}, {KEY_RIGHT, Key::right},
        {KEY_ENTER, Key::enter}, {KEY_KPENTER, Key::enter}, {KEY_ESC, Key::back},
        {KEY_1, Key::one}, {KEY_2, Key::two}, {KEY_3, Key::three},
        {KEY_4, Key::four}, {KEY_5, Key::five}, {KEY_6, Key::six}, {KEY_BACKSPACE, Key::backspace},
        {KEY_SPACE, Key::none},
    };
    for (const auto& entry : cases) {
        check(map_evdev_key(entry.code) == entry.key, "Unexpected evdev key mapping");
    }
}

struct TempDirectory {
    TempDirectory()
    {
        auto name = (fs::temp_directory_path() / "zml-ui-XXXXXX").string();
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

void home_navigation(const fs::path& config)
{
    constexpr std::array expected{
        Screen::catalog, Screen::sessions, Screen::diagnostics, Screen::settings, Screen::about, Screen::exit,
    };
    constexpr std::array codes{KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6};
    App sequential(config);
    check(!sequential.dispatch(Key::up), "Home first row stays bounded");
    for (std::size_t row = 0; row < expected.size(); ++row) {
        App direct(config);
        EvdevTextKeys keys;
        check(handle_evdev_key(direct, keys, codes[row], 1) &&
              direct.screen() == expected[row] && direct.home_index() == static_cast<int>(row),
              "Each evdev digit opens the corresponding visual Home entry");
        check(sequential.home_index() == static_cast<int>(row), "Sequential Home selection matches visual row");
        if (row + 1 == expected.size()) {
            check(!sequential.dispatch(Key::down), "Home last row stays bounded");
        }
        check(sequential.dispatch(Key::enter) && sequential.screen() == expected[row],
              "Enter opens the visual Home entry");
        if (row + 1 < expected.size()) {
            check(sequential.dispatch(Key::back) && sequential.screen() == Screen::home &&
                  sequential.home_index() == static_cast<int>(row) && sequential.dispatch(Key::down),
                  "Esc restores Home selection before moving to the next entry");
        }
    }
}

void home_and_catalog(const fs::path& config)
{
    App app(config);
    check(app.screen() == Screen::home && app.home_index() == 0, "Home starts at Modules");
    check(!app.dispatch(Key::up), "Home top stays bounded");
    check(app.dispatch(Key::down) && app.home_index() == 1, "Home moves down");
    check(app.dispatch(Key::enter) && app.screen() == Screen::sessions, "Lab Sessions follows Modules");
    check(app.dispatch(Key::back) && app.screen() == Screen::home, "Sessions return Home");
    check(app.dispatch(Key::two) && app.screen() == Screen::sessions, "Home shortcut 2 opens Sessions");
    app.dispatch(Key::back);
    check(app.dispatch(Key::down) && app.dispatch(Key::enter) && app.screen() == Screen::diagnostics,
          "Enter opens diagnostics after Sessions");
    check(app.dispatch(Key::enter) && app.diagnostics().page() == BusPage::adapters &&
          !app.diagnostics().snapshot() && !app.dispatch(Key::enter), "Diagnostics starts without a snapshot");
    check(app.dispatch(Key::back) && app.diagnostics().page() == BusPage::overview, "Inventory returns to overview");
    check(app.dispatch(Key::back) && app.screen() == Screen::home, "Diagnostics returns Home");
    check(app.dispatch(Key::five) && app.screen() == Screen::about, "Home shortcut opens About");
    check(app.dispatch(Key::back) && app.screen() == Screen::home, "About returns Home");
    check(app.dispatch(Key::one) && app.screen() == Screen::catalog, "Home shortcut opens catalog");
    check(!app.dispatch(Key::up), "Catalog top stays bounded");

    constexpr std::array expected{
        "M5Stack Unit ENV-II", "M5Stack Unit Joystick2", "M5Stack Unit Scroll",
        "M5Stack Unit Step16", "M5Stack Unit ByteButton", "M5Stack Unit PaHub v2.1",
        "M5Stack Unit EXT.IO2", "M5Stack Unit Dual Button", "M5Stack Unit RGB",
        "M5Stack Unit FlashLight AW3641", "M5Stack Unit Infrared", "M5Stack Cap LoRa-1262",
    };
    constexpr std::array expected_types{ModuleType::envii, ModuleType::joystick2, ModuleType::scroll,
        ModuleType::step16, ModuleType::bytebutton, ModuleType::pahub, ModuleType::extio,
        ModuleType::dual_button, ModuleType::rgb, ModuleType::flashlight, ModuleType::infrared,
        ModuleType::lora};
    std::set<Icon> icons;
    Frame frame;
    for (int i = 0; i < static_cast<int>(expected.size()); ++i) {
        if (i > 0) {
            check(app.dispatch(Key::down), "Catalog advances");
        }
        check(app.module_index() == i, "Catalog selection matches catalog entry");
        check(i >= app.first_module() && i < app.first_module() + catalog_rows,
              "Selected module is in the viewport");
        const auto& module = modules[i];
        check(module.name == expected[i] && !module.description.empty(), "Catalog content");
        check(module.icon != Icon{} && icons.insert(module.icon).second, "Nonempty distinct icon");
        check(module.type == expected_types[i], "Only implemented modules have a test action");
        check(app.dispatch(Key::enter) && app.screen() == Screen::details, "Enter opens module details");
        render(app, frame);
        if (module.type == ModuleType::catalog_only) {
            check(!app.dispatch(Key::enter) && !app.dispatch(Key::right) && app.screen() == Screen::details,
                  "Planned module detail provides no test action");
        }
        check(app.dispatch(Key::back) && app.screen() == Screen::catalog && app.module_index() == i,
              "Details returns to selected row");
    }
    check(!app.dispatch(Key::down) && app.first_module() == 7, "Catalog bottom stays bounded");
    for (int i = 11; i > 0; --i) {
        check(app.dispatch(Key::up), "Catalog scrolls in reverse");
    }
    check(app.first_module() == 0 && app.module_index() == 0, "Catalog returns to top");
    check(app.dispatch(Key::back) && app.screen() == Screen::home, "Catalog returns Home");
    check(app.dispatch(Key::six) && app.screen() == Screen::exit, "Exit terminates navigation");
    check(!app.dispatch(Key::one), "Exited application stays exited");
}

void preferences(const fs::path& dir)
{
    const auto config = dir / "fresh/appearance.conf";
    const auto fallback = Preferences{};
    check(load_preferences(config) == fallback, "Missing file defaults");
    check(setenv("XDG_CONFIG_HOME", dir.c_str(), 1) == 0, "Set XDG test directory");
    check(user_config_path() == dir / "zero-module-lab/appearance.conf", "XDG config location");
    check(setenv("XDG_CONFIG_HOME", "relative", 1) == 0 &&
          setenv("HOME", dir.c_str(), 1) == 0, "Set HOME fallback");
    check(user_config_path() == dir / ".config/zero-module-lab/appearance.conf", "HOME config fallback");
    {
        App app(config);
        check(app.dispatch(Key::four) && app.screen() == Screen::settings, "Home opens Settings");
        check(app.dispatch(Key::left) && app.appearance().skin == Skin::retro, "Skin wraps and previews");
        check(!fs::exists(config), "Preview writes nothing");
        check(app.dispatch(Key::back) && app.appearance() == fallback, "Escape reverts preview");
        check(app.dispatch(Key::four) && app.dispatch(Key::right), "Select next skin");
        check(app.dispatch(Key::down) && app.dispatch(Key::right), "Dark/light preview is independent");
        check(app.appearance() == Preferences{Skin::industrial, Mode::light}, "Both choices previewed");
        check(app.dispatch(Key::enter) && app.save_status() == SaveStatus::saved, "Confirmed save");
        check(!app.has_preview() && fs::is_regular_file(config), "Commit stores the active choice");
        const auto written = fs::last_write_time(config);
        check(app.dispatch(Key::enter) && app.save_status() == SaveStatus::unchanged &&
              fs::last_write_time(config) == written, "Repeated confirmation skips writes");
    }
    const App restarted(config);
    check(restarted.appearance() == Preferences{Skin::industrial, Mode::light},
          "New app lifetime reloads confirmed preferences");

    for (const char* malformed : {"corrupt", "skin=unknown\nmode=dark\n", "skin=retro\nmode=invalid\n",
                                "skin=retro\nmode=light", "skin=retro\nmode=light\nextra=value\n"}) {
        std::ofstream(config) << malformed;
        check(load_preferences(config) == fallback, "Malformed configuration falls back");
    }

    const auto blocked = dir / "blocked.conf";
    fs::create_directory(blocked);
    App failing(blocked);
    check(failing.dispatch(Key::four) && failing.dispatch(Key::right) && failing.dispatch(Key::enter),
          "Attempt to confirm with an unavailable destination");
    check(failing.save_status() == SaveStatus::failed && failing.has_preview(),
          "Failed replacement stays unsaved");
    check(fs::is_directory(blocked), "Failed save preserves destination");
    for (const auto& entry : fs::directory_iterator(dir)) {
        check(entry.path().filename().string().find("blocked.conf.") != 0, "Failed save removes its temporary file");
    }
    check(failing.dispatch(Key::back) && failing.appearance() == fallback, "Failed preview is discarded on exit");
}

void image(const fs::path& target, const Frame& frame)
{
    std::ofstream output(target, std::ios::binary);
    output << "P6\n" << width << ' ' << height << "\n255\n";
    for (const auto pixel : frame) {
        const unsigned char rgb[]{static_cast<unsigned char>(pixel >> 16),
                                  static_cast<unsigned char>(pixel >> 8),
                                  static_cast<unsigned char>(pixel)};
        output.write(reinterpret_cast<const char*>(rgb), sizeof rgb);
    }
    check(output.good(), "Write screenshot");
}

void envii_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    constexpr EnvTime start{10s};
    Frame frame;
    const auto capture = [&](const App& app, const char* state) {
        render(app, frame);
        if (!screenshots.empty()) {
            image(screenshots / (prefix + "-envii-" + state + ".ppm"), frame);
        }
    };
    const auto open_details = [start](App& app) {
        check(app.dispatch(Key::one, start) && app.dispatch(Key::enter, start) &&
              app.screen() == Screen::details, "Open ENV-II details");
    };
    const auto run_mock = [&](App& app) {
        open_details(app);
        check(app.dispatch(Key::enter, start) && app.screen() == Screen::envii &&
              app.env_session().state() == EnvState::ready && app.wait_ms(start) == -1,
              "Opening Mock demo leaves it idle until Enter");
        capture(app, "ready");
        check(app.dispatch(Key::enter, start) && app.wait_ms(start) == 0, "Enter schedules the demo");
        for (auto now = start; now < start + 8s; now += 1s) {
            app.tick(now);
            app.tick(now + 1ms);
            app.tick(now + 10ms);
            app.tick(now + 21ms);
        }
    };

    App app(config);
    run_mock(app);
    check(app.env_session().history().size() == 8 && app.env_metric() == EnvMetric::temperature,
          "Ready demo updates a real elapsed history and defaults to the temperature graph");
    capture(app, "normal");
    const auto temperature_frame = frame;
    check(app.dispatch(Key::right, start + 7021ms) && app.env_metric() == EnvMetric::humidity,
          "C selects humidity");
    render(app, frame);
    check(frame != temperature_frame, "Changing the graph metric updates the rendering");
    check(app.dispatch(Key::right, start + 7021ms) && app.env_metric() == EnvMetric::pressure &&
          app.dispatch(Key::left, start + 7021ms) && app.env_metric() == EnvMetric::humidity,
          "Z and C can select all graphed metrics");

    check(app.dispatch(Key::enter, start + 7021ms) && app.env_session().state() == EnvState::paused,
          "Enter pauses the demo");
    capture(app, "paused");
    check(app.dispatch(Key::enter, start + 7021ms), "Enter resumes the demo");
    app.tick(start + 9021ms);
    check(app.env_session().reading(EnvMetric::humidity).stale, "Late sampling marks the old value stale");
    capture(app, "stale");
    check(app.dispatch(Key::back, start + 9021ms) && app.screen() == Screen::details &&
          !app.tick(start + 9041ms) && app.env_session().history().empty(),
          "Esc clears pending sample and history before returning to details");

    check(app.dispatch(Key::down, start + 9041ms) && app.env_route_choice() == EnvRoute::grove &&
          app.dispatch(Key::enter, start + 9041ms) && app.env_session().state() == EnvState::blocked,
          "Live Grove is a blocked information screen");
    check(!app.dispatch(Key::enter, start + 9041ms) && app.wait_ms(start + 9041ms) == -1,
          "Blocked UI cannot activate or schedule transport");
    capture(app, "blocked");

    App partial(config, MockEnvTransport::Scenario::bad_pressure_id);
    run_mock(partial);
    check(partial.env_session().reading(EnvMetric::temperature).value &&
          !partial.env_session().reading(EnvMetric::pressure).value,
          "The demo can render partial readings with an explicitly injected mock fault");
    capture(partial, "partial");
}

BusSnapshot unavailable_bus()
{
    BusSnapshot data;
    data.i2c = MetaState::unreadable;
    return data;
}

BusSnapshot failed_bus()
{
    BusSnapshot data;
    data.failed = true;
    return data;
}

BusSnapshot partial_bus()
{
    auto data = fixture_bus_snapshot();
    data.i2c_partial = true;
    data.adapters[1].name.value = std::string(220, 'W');
    data.adapters[1].clients[0].name.value = std::string(220, 'M');
    return data;
}

void bus_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    Frame frame;
    const auto capture = [&](const App& app, const char* name, bool all = false) {
        render(app, frame);
        if (!screenshots.empty() && (all || prefix == "digital-lab-dark")) {
            image(screenshots / (prefix + "-bus-" + name + ".ppm"), frame);
        }
    };
    App app(config);
    check(app.dispatch(Key::three) && app.diagnostics().mock(), "Diagnostics fixture is explicitly marked mock");
    capture(app, "before-refresh");
    const Frame idle = frame;
    check(app.dispatch(Key::left), "Z refreshes diagnostics");
    capture(app, "overview", true);
    check(frame != idle, "Overview changes when the snapshot arrives");
    check(app.dispatch(Key::enter) && app.diagnostics().page() == BusPage::adapters, "Open I2C inventory");
    capture(app, "i2c-adapters");
    check(app.dispatch(Key::enter) && app.diagnostics().adapter()->number == 0, "Open mux child");
    capture(app, "platform-mux");
    check(app.dispatch(Key::enter) && app.diagnostics().count() == 0, "Empty client list for adapter zero");
    capture(app, "empty");
    check(app.dispatch(Key::back) && app.dispatch(Key::back) && app.dispatch(Key::down) &&
          app.dispatch(Key::enter) && app.diagnostics().adapter()->shared_cardputer_bus, "Open shared I2C1");
    capture(app, "i2c-adapter-detail");
    check(app.dispatch(Key::enter) && app.diagnostics().count() == 6, "Open six kernel clients");
    capture(app, "i2c-clients");
    check(app.dispatch(Key::down) && app.dispatch(Key::down) && app.dispatch(Key::enter) &&
          app.diagnostics().client()->address_code == 0x34, "Open client details");
    capture(app, "i2c-client-detail");
    for (int i = 0; i < 4; ++i) app.dispatch(Key::back);
    check(app.diagnostics().page() == BusPage::overview, "Return to diagnostics overview");
    check(app.dispatch(Key::down) && app.dispatch(Key::enter) && app.diagnostics().page() == BusPage::spi,
          "Open SPI inventory");
    capture(app, "spi");
    app.dispatch(Key::enter);
    capture(app, "spi-node-detail");
    app.dispatch(Key::back);
    app.dispatch(Key::back);
    check(app.dispatch(Key::down) && app.dispatch(Key::enter) && app.diagnostics().page() == BusPage::uart,
          "Open UART inventory");
    capture(app, "uart");
    app.dispatch(Key::down);
    app.dispatch(Key::enter);
    capture(app, "uart-alias");
    app.dispatch(Key::back);
    app.dispatch(Key::back);
    check(app.dispatch(Key::down) && app.dispatch(Key::enter) && app.diagnostics().page() == BusPage::ports,
          "Open Grove and EXT safety");
    capture(app, "safety");
    app.dispatch(Key::enter);
    capture(app, "port-controls");

    for (const auto& fixture : std::array<std::pair<BusProvider, const char*>, 3>{
             {{unavailable_bus, "unavailable"}, {failed_bus, "error"}, {partial_bus, "partial"}}}) {
        App state(config, MockEnvTransport::Scenario::normal, fixture.first);
        state.dispatch(Key::three);
        state.dispatch(Key::left);
        state.dispatch(Key::enter);
        capture(state, fixture.second);
        if (state.diagnostics().count()) {
            state.dispatch(Key::down);
            state.dispatch(Key::enter);
            capture(state, "long-name");
            state.dispatch(Key::enter);
            capture(state, "long-client-list");
            state.dispatch(Key::enter);
            capture(state, "long-client-detail");
        }
    }
}

void empty_bus_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    constexpr std::array pages{BusPage::adapters, BusPage::spi, BusPage::uart};
    constexpr std::array names{"i2c", "spi", "uart"};
    const auto empty = [] {
        BusSnapshot snapshot;
        snapshot.i2c = snapshot.dev = MetaState::known;
        return snapshot;
    }();
    App app(config);
    Frame reference, frame;
    check(app.dispatch(Key::three), "Open diagnostics for empty inventories");
    for (std::size_t i = 0; i < pages.size(); ++i) {
        if (i != 0) check(app.dispatch(Key::down), "Select the next empty inventory");
        check(app.dispatch(Key::enter) && app.diagnostics().page() == pages[i], "Open the empty inventory");
        const bool i2c = pages[i] == BusPage::adapters;
        auto partial = empty;
        (i2c ? partial.i2c_partial : partial.dev_partial) = true;
        auto unrelated = empty;
        (i2c ? unrelated.dev_partial : unrelated.i2c_partial) = true;

        app.complete_bus_request(empty);
        render(app, reference);
        app.complete_bus_request(unrelated);
        render(app, frame);
        check(frame == reference, "An incomplete sibling section does not change complete empty wording");
        app.complete_bus_request(partial);
        render(app, frame);
        check(frame != reference, "An empty partial inventory differs from a complete empty inventory");
        if (!screenshots.empty()) {
            image(screenshots / (prefix + "-bus-empty-partial-" + names[i] + ".ppm"), frame);
        }

        for (const auto state : {MetaState::missing, MetaState::unreadable, MetaState::inconsistent,
                                 MetaState::limited, MetaState::unsupported}) {
            auto unavailable = empty;
            (i2c ? unavailable.i2c : unavailable.dev) = state;
            app.complete_bus_request(unavailable);
            render(app, reference);
            (i2c ? unavailable.i2c_partial : unavailable.dev_partial) = true;
            app.complete_bus_request(unavailable);
            render(app, frame);
            check(frame == reference, "Partial flag preserves the specific unavailable reason");
        }
        auto failure = empty;
        failure.failed = true;
        app.complete_bus_request(failure);
        render(app, reference);
        partial.failed = true;
        app.complete_bus_request(partial);
        render(app, frame);
        check(frame == reference, "Failed snapshot takes precedence over the partial flag");
        check(app.dispatch(Key::back), "Return from the empty inventory");
    }
}

void session_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    TempDirectory temp;
    App app(config, temp.path / "sessions");
    Frame frame;
    auto capture = [&](const char* name) {
        render(app, frame);
        if (!screenshots.empty()) image(screenshots / (prefix + "-sessions-" + name + ".ppm"), frame);
    };

    app.dispatch(Key::two);
    capture("empty");
    app.dispatch(Key::enter);
    app.accept_text(std::string(32, 'W'));
    capture("editor");
    app.dispatch(Key::enter);
    check(app.sessions().page() == SessionPage::details, "Confirmed draft opens Details");
    capture("details");
    for (int i = 0; i < static_cast<int>(SessionAction::duplicate); ++i) app.dispatch(Key::down);
    app.dispatch(Key::enter);
    check(app.sessions().edit() == SessionEdit::duplicate, "Duplicate uses shared appearance");
    capture("duplicate");
    app.dispatch(Key::back);
    for (int i = 0; i < static_cast<int>(SessionAction::remove); ++i) app.dispatch(Key::down);
    app.dispatch(Key::enter);
    check(app.sessions().page() == SessionPage::delete_confirm, "Delete preview uses shared appearance");
    capture("delete");
    app.dispatch(Key::back);
    app.dispatch(Key::back);
    const auto storage = temp.path / "sessions";
    const SessionStore store(storage);
    for (const auto* name : {"Bench A", "Bench C", "Bench D", "Bench E", "Bench F"}) {
        check(store.create({new_session_id(), name, {}}) == SessionResult::ok, "Populate session list");
    }
    app.dispatch(Key::back);
    app.dispatch(Key::two);
    for (int i = 0; i < 6; ++i) app.dispatch(Key::down);
    check(app.sessions().first() == 2, "Scroll enough to expose the selected long name");
    capture("list");
    App blocked(config, config / "unavailable");
    blocked.dispatch(Key::two);
    render(blocked, frame);
    if (!screenshots.empty()) image(screenshots / (prefix + "-sessions-load-error.ppm"), frame);
    blocked.dispatch(Key::enter);
    blocked.accept_text("Keep this draft");
    blocked.dispatch(Key::enter);
    check(blocked.wants_text() && blocked.sessions().result() == SessionResult::unavailable &&
          blocked.sessions().name() == "Keep this draft", "Failed save retains edits");
    render(blocked, frame);
    if (!screenshots.empty()) image(screenshots / (prefix + "-sessions-save-error.ppm"), frame);
}

void builder_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    const TempDirectory temp;
    const LabSession example{std::string(32, 'a'), "Workshop Sensor Bench", {
        {std::string(32, 'b'), "m5stack.pahub-2-1", {RouteKind::grove, {}, {}}, true, {}},
        {std::string(32, 'c'), "m5stack.env-ii", {RouteKind::parent, std::string(32, 'b'), 2}, true,
         {1, "graph=humidity"}},
        {std::string(32, 'd'), "m5stack.env-ii", {RouteKind::parent, std::string(32, 'b'), 5}, false,
         {1, "graph=pressure"}},
        {std::string(32, 'e'), "m5stack.rgb", {}, true, {1, "led=blue"}},
    }};
    const auto directory = temp.path / "sessions";
    check(SessionStore(directory).create(example) == SessionResult::ok, "Build renderer fixture for planned setup");
    App app(config, directory);
    auto keys = [&](std::initializer_list<Key> sequence) {
        for (const auto key : sequence) check(app.dispatch(key), "Builder render fixture navigation");
    };
    auto capture = [&](SessionPage page, const char* name) {
        check(app.sessions().page() == page, "Render the expected builder page");
        Frame frame;
        render(app, frame);
        if (!screenshots.empty()) image(screenshots / (prefix + "-builder-" + name + ".ppm"), frame);
    };
    keys({Key::two, Key::down, Key::enter, Key::down, Key::enter, Key::enter});
    capture(SessionPage::module_picker, "picker");
    keys({Key::back, Key::down, Key::down, Key::enter, Key::right, Key::down, Key::down, Key::down});
    capture(SessionPage::instance_editor, "instance");
    keys({Key::back});
    capture(SessionPage::setup, "setup");
    keys({Key::down, Key::down, Key::down});
    capture(SessionPage::setup, "save");
    keys({Key::up, Key::up, Key::up});
    keys({Key::back});
    capture(SessionPage::discard_setup_confirm, "discard");
    keys({Key::back, Key::up, Key::enter, Key::down, Key::down, Key::down, Key::down, Key::enter});
    capture(SessionPage::remove_instance_confirm, "remove");
    keys({Key::back, Key::back, Key::down, Key::down, Key::down, Key::enter,
          Key::down, Key::down, Key::down, Key::right});
    capture(SessionPage::instance_editor, "led-plan");
    keys({Key::back, Key::up, Key::up, Key::up, Key::enter,
          Key::down, Key::down, Key::down, Key::left});
    capture(SessionPage::instance_editor, "mask-plan");
}

void explorer_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    const TempDirectory temp;
    const auto id = [](char hex) { return std::string(32, hex); };
    const LabSession example{id('a'), "Workshop Sensor Bench", {
        {id('b'), "m5stack.pahub-2-1", {RouteKind::grove, {}, {}}, true, {1, "mask=5"}},
        {id('c'), "m5stack.env-ii", {RouteKind::parent, id('b'), 2}, true, {1, "graph=humidity"}},
        {id('d'), "m5stack.env-ii", {RouteKind::parent, id('b'), 5}, false, {1, "graph=pressure"}},
        {id('e'), "m5stack.lora-1262", {RouteKind::ext, {}, {}}, false, {}},
        {id('f'), "m5stack.rgb", {}, false, {1, "led=blue"}},
        {id('1'), "future.sensor", {RouteKind::grove, {}, {}}, false, {83, {"\0\xff", 2}}},
    }};
    const auto directory = temp.path / "sessions";
    check(SessionStore(directory).create(example) == SessionResult::ok, "Build Explorer render fixture");
    App app(config, directory);
    constexpr ExplorerTime start{10s};
    auto keys = [&](std::initializer_list<Key> sequence) {
        for (const auto key : sequence) check(app.dispatch(key, start), "Explorer render fixture navigation");
    };
    auto capture = [&](ExplorerPage page, const char* name) {
        check(app.sessions().explorer() && app.sessions().explorer()->page() == page,
              "Render the expected Explorer page");
        Frame frame;
        render(app, frame);
        if (!screenshots.empty()) image(screenshots / (prefix + "-explorer-" + name + ".ppm"), frame);
        return frame;
    };
    keys({Key::two, Key::down, Key::enter, Key::enter});
    const auto initial = capture(ExplorerPage::topology, "unknown");
    keys({Key::enter});
    capture(ExplorerPage::scenarios, "scenarios");
    keys({Key::enter});
    const auto present = capture(ExplorerPage::topology, "present");
    check(initial != present, "Applying a scenario changes rendered topology");
    keys({Key::right});
    capture(ExplorerPage::topology, "page");
    keys({Key::down, Key::enter});
    capture(ExplorerPage::instance, "unsupported");
    check(!app.dispatch(Key::enter, start), "Unknown type has no observation editor");
    keys({Key::back, Key::left, Key::down, Key::enter});
    capture(ExplorerPage::instance, "inspect");
    keys({Key::enter});
    capture(ExplorerPage::observation, "observation");
    keys({Key::back, Key::back, Key::up, Key::up, Key::up, Key::enter, Key::down, Key::enter});
    const auto missing = capture(ExplorerPage::topology, "missing");
    check(app.tick(start + 500ms), "Missing icon changes phase");
    const auto dimmed = capture(ExplorerPage::topology, "missing-dim");
    check(missing != dimmed, "Missing animation repaints the icon");
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (missing[y * width + x] != dimmed[y * width + x]) {
                check(x >= 48 && x < 64 && y >= 130 && y < 146, "Only the missing icon pulses");
            }
        }
    }
    keys({Key::up, Key::enter});
    capture(ExplorerPage::readiness, "readiness");
    keys({Key::enter});
    capture(ExplorerPage::summary, "summary");
    auto runtime_image = [&](RuntimePage page, const char* name) {
        const auto* runtime = app.sessions().runtime();
        check(runtime && runtime->page() == page, "Render the expected runtime page");
        Frame frame;
        render(app, frame);
        if (!screenshots.empty()) image(screenshots / (prefix + "-runtime-" + name + ".ppm"), frame);
        return frame;
    };
    keys({Key::enter, Key::down, Key::down});
    runtime_image(RuntimePage::workspace, "missing");
    keys({Key::right});
    runtime_image(RuntimePage::workspace, "unavailable");
    keys({Key::back, Key::down, Key::enter, Key::up, Key::enter, Key::up, Key::enter,
          Key::up, Key::enter, Key::enter, Key::enter});
    runtime_image(RuntimePage::workspace, "workspace");
    keys({Key::down, Key::enter});
    const auto first = runtime_image(RuntimePage::module, "env-1");
    keys({Key::back, Key::down, Key::enter});
    check(first != runtime_image(RuntimePage::module, "env-2"), "Distinct ENV-II instances");
    keys({Key::back, Key::back});
    runtime_image(RuntimePage::stop, "stop");
    keys({Key::down, Key::enter, Key::up, Key::enter, Key::down, Key::down, Key::down, Key::enter});
    capture(ExplorerPage::topology, "hub");
}

void configuration_appearance(const fs::path& config, const fs::path& screenshots, const std::string& prefix)
{
    const TempDirectory temp;
    const auto fixture = fs::path(__FILE__).parent_path() / "fixtures/zml-06e/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.zml";
    const auto file = temp.path / fixture.filename();
    fs::copy_file(fixture, file);
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write);
    auto bytes = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    App app(config, temp.path);
    constexpr EnvTime now{10s};
    auto keys = [&](std::initializer_list<Key> sequence) {
        for (auto key : sequence) check(app.dispatch(key, now), "Session config QA navigation");
    };
    keys({Key::two, Key::down, Key::enter, Key::enter, Key::enter, Key::enter, Key::up, Key::enter});
    const auto& sessions = app.sessions();
    const auto* explorer = sessions.explorer();
    check(explorer && explorer->counts().available == 7 && !app.dispatch(Key::enter, now) &&
          !sessions.runtime(), "All present cannot run unassigned RGB or FlashLight");
    keys({Key::back, Key::right, Key::right});
    for (int i = 0; i < 2; ++i)
        keys({Key::down, Key::enter, Key::enter, Key::left, Key::left, Key::enter, Key::back});
    keys({Key::left, Key::left, Key::up, Key::enter, Key::enter});
    check(explorer->counts().available == 9 && explorer->can_start() && !sessions.runtime(),
          "Local mocks ready, no initialization before Start");
    keys({Key::enter});
    auto state = [&](int row) -> const UnitMockState& { return sessions.runtime()->row(row).unit()->state(); };
    auto verify_start = [&] {
        check(sessions.runtime() && sessions.runtime()->available() == 9 && app.wait_ms(now) == -1,
              "Nine idle instances");
        const auto* env = sessions.runtime()->row(5).env();
        check(env && env->metric == EnvMetric::pressure && env->session.state() == EnvState::ready &&
              env->session.history().empty(), "Idle Pressure graph");
        check(std::get<PaHubMock>(state(0)).mask() == 0x29 &&
              std::get<Step16Mock>(state(1)).indicator() == 0x7f4000 &&
              std::get<Step16Mock>(state(2)).indicator() == 0x00007f &&
              std::get<ExtIoMock>(state(4)).channel().mode == ExtMode::adc &&
              std::get<LoraMock>(state(6)).bandwidth() == 500 &&
              std::get<FlashLightMock>(state(8)).mode() == FlashMode::flash &&
              std::get<FlashLightMock>(state(8)).light() == LightState::off, "Per-instance fixture settings");
    };
    verify_start();
    constexpr std::array names{"hub", "step-amber", "step-blue", "bytebutton", "extio", "pressure",
                               "lora", "rgb", "flashlight"};
    Frame frame;
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
        if (i) keys({Key::down});
        keys({Key::enter});
        check(sessions.runtime()->page() == RuntimePage::module && sessions.runtime()->focus() == i,
              "Render configured instance");
        render(app, frame);
        if (!screenshots.empty()) image(screenshots / (prefix + "-config-" + names[i] + ".ppm"), frame);
        auto pixel = [&](int x, int y) { return frame[y * width + x]; };
        if (i == 1 || i == 2) check(pixel(60, 134) == (i == 1 ? 0x7f4000U : 0x00007fU), "Step16 lamps");
        if (i == 3) check(pixel(20, 78) == 0x00ff00 && pixel(80, 125) == 0x00ff00, "Green first and last LEDs");
        if (i == 7) check(pixel(30, 132) == 0xff0000 && !pixel(25, 93) && !pixel(60, 93) && !pixel(95, 93),
                          "Red RGB preview with all applied lamps off");
        keys({Key::back});
    }
    keys({Key::left, Key::left, Key::enter, Key::enter, Key::back, Key::down, Key::enter,
          Key::down, Key::down, Key::down, Key::right, Key::back, Key::right, Key::back, Key::enter,
          Key::left, Key::down, Key::enter});
    check(sessions.runtime()->available() == 9 && std::get<PaHubMock>(state(0)).mask() == 0x28 &&
          std::get<Step16Mock>(state(1)).preset() == 0 && std::get<Step16Mock>(state(2)).indicator() == 0x00007f,
          "Paging, Cancel and re-entry preserve local edits");
    keys({Key::back, Key::back, Key::down, Key::enter});
    check(!sessions.runtime() && explorer->counts().available == 9 && bytes(file) == bytes(fixture),
          "Stop preserves observations and exact fixture");
    keys({Key::enter, Key::enter, Key::enter});
    verify_start();
    keys({Key::back, Key::down, Key::enter, Key::back, Key::back, Key::back, Key::one,
          Key::down, Key::down, Key::down, Key::enter, Key::enter});
    check(app.unit_mock() && std::get<Step16Mock>(app.unit_mock()->state()).preset() == 0 &&
          bytes(file) == bytes(fixture), "Standalone Step16 still starts Off");
}

void appearances(const fs::path& config, const fs::path& screenshots)
{
    Frame frame;
    std::set<std::uint32_t> backgrounds;
    constexpr std::array skin_files{"digital-lab", "industrial-instrument", "retro-terminal"};
    constexpr std::array mode_files{"dark", "light"};
    if (!screenshots.empty()) {
        fs::create_directories(screenshots);
    }

    for (int skin = 0; skin < 3; ++skin) {
        for (int mode = 0; mode < 2; ++mode) {
            const Preferences expected{static_cast<Skin>(skin), static_cast<Mode>(mode)};
            check(save_preferences(config, expected), "Save appearance combination");
            App app(config);
            check(app.appearance() == expected, "Load appearance combination");
            const auto prefix = std::string(skin_files[skin]) + "-" + mode_files[mode];

            auto capture = [&](const char* name) {
                render(app, frame);
                if (!screenshots.empty() && (skin == 0 && mode == 0)) {
                    image(screenshots / (std::string(name) + ".ppm"), frame);
                }
            };
            render(app, frame);
            check(backgrounds.insert(frame[30 * width]).second, "Appearance combinations differ");
            if (!screenshots.empty()) {
                image(screenshots / (prefix + "-home.ppm"), frame);
            }

            app.dispatch(Key::four);
            render(app, frame);
            if (!screenshots.empty()) {
                image(screenshots / (prefix + "-settings.ppm"), frame);
            }
            app.dispatch(Key::right);
            render(app, frame);
            app.dispatch(Key::back);
            app.dispatch(Key::one);
            capture("module-catalog");
            for (std::size_t module = 0; module < modules.size(); ++module) {
                app.dispatch(Key::enter);
                render(app, frame);
                if (skin == 0 && mode == 0 && !screenshots.empty() && (module == 0 || module == 9)) {
                    image(screenshots / (module == 0 ? "module-detail.ppm" : "module-detail-flashlight.ppm"), frame);
                }
                const auto type = modules[module].type;
                if (type != ModuleType::catalog_only && type != ModuleType::envii) {
                    check(app.dispatch(Key::enter) && app.screen() == Screen::unit_mock, "Open explicit module mock");
                    render(app, frame);
                    const auto ready = frame;
                    check(app.dispatch(type == ModuleType::dual_button ? Key::enter : Key::right),
                          "First mock control changes fixture or selected output");
                    render(app, frame);
                    check(frame != ready, "Mock interaction redraws the module in each appearance");
                    const auto press = [&](std::initializer_list<Key> keys) {
                        for (const auto key : keys) check(app.dispatch(key), "Drive appearance mock fixture");
                    };
                    switch (type) {
                    case ModuleType::joystick2:
                        press({Key::down, Key::enter, Key::down, Key::right});
                        break;
                    case ModuleType::scroll:
                        press({Key::down, Key::right, Key::down, Key::down, Key::down, Key::left, Key::up, Key::up, Key::up});
                        break;
                    case ModuleType::step16:
                        press({Key::left, Key::left, Key::down, Key::down, Key::down, Key::right});
                        break;
                    case ModuleType::bytebutton:
                        press({Key::down, Key::right, Key::enter, Key::down, Key::left, Key::down, Key::right});
                        break;
                    case ModuleType::pahub:
                        press({Key::enter, Key::right, Key::right, Key::enter});
                        break;
                    case ModuleType::extio:
                        press({Key::down, Key::right, Key::right, Key::enter, Key::down, Key::right, Key::right,
                               Key::right, Key::right, Key::right, Key::right, Key::right, Key::right});
                        break;
                    case ModuleType::flashlight:
                        press({Key::down, Key::enter});
                        break;
                    case ModuleType::infrared:
                        press({Key::left, Key::down, Key::down, Key::enter});
                        break;
                    case ModuleType::lora:
                        press({Key::down, Key::down, Key::down, Key::down, Key::enter});
                        check(app.tick(EnvClock::now() + 300ms), "Render synthetic RX without sleeping");
                        break;
                    case ModuleType::dual_button:
                        check(app.tick(EnvClock::now() + 1200ms), "Render timed hold without sleeping");
                        break;
                    case ModuleType::rgb:
                        press({Key::down, Key::right, Key::down, Key::down, Key::down, Key::down, Key::down,
                               Key::enter, Key::up, Key::up, Key::up, Key::up, Key::up, Key::right});
                        break;
                    default: break;
                    }
                    render(app, frame);
                    if (!screenshots.empty()) {
                        const auto name = modules[module].id.substr(std::string_view("m5stack.").size());
                        image(screenshots / (prefix + "-mock-" + std::string(name) + ".ppm"), frame);
                    }
                    if (type == ModuleType::lora) {
                        press({Key::down, Key::right});
                        render(app, frame);
                        if (!screenshots.empty()) image(screenshots / (prefix + "-mock-lora-gnss.ppm"), frame);
                    }
                    while (app.dispatch(Key::down)) render(app, frame);
                    check(app.dispatch(Key::backspace) && app.screen() == Screen::details && !app.unit_mock(),
                          "Mock returns to details and releases runtime state");
                }
                app.dispatch(Key::back);
                app.dispatch(Key::down);
                if (module == 5) {
                    capture("module-catalog-middle");
                }
            }
            capture("module-catalog-end");
            app.dispatch(Key::back);
            app.dispatch(Key::three);
            capture("bus-diagnostics");
            app.dispatch(Key::back);
            app.dispatch(Key::five);
            capture("about");
            envii_appearance(config, screenshots, prefix);
            bus_appearance(config, screenshots, prefix);
            empty_bus_appearance(config, screenshots, prefix);
            session_appearance(config, screenshots, prefix);
            builder_appearance(config, screenshots, prefix);
            explorer_appearance(config, screenshots, prefix);
            configuration_appearance(config, screenshots, prefix);
        }
    }
}

} // namespace

int main(int argc, char* argv[])
{
    const bool capture = argc == 3 && std::string_view(argv[1]) == "--screenshots";
    check(argc == 1 || capture, "Usage: zml-ui-tests [--screenshots DIRECTORY]");
    const TempDirectory temp;
    evdev_keymap();
    home_navigation(temp.path / "missing.conf");
    home_and_catalog(temp.path / "missing.conf");
    preferences(temp.path);
    appearances(temp.path / "appearance.conf", capture ? fs::path(argv[2]) : fs::path{});
}

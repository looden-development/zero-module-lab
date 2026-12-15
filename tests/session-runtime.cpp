#include "app.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>

namespace {
using namespace zml;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

void check(bool ok, const char* message)
{
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

std::string id(int n) { return std::string(32, "0123456789abcdef"[n]); }
const PlannedRoute grove{RouteKind::grove, {}, {}};
const PlannedRoute ext{RouteKind::ext, {}, {}};

struct Bench {
    static fs::path directory()
    {
        auto path = (fs::temp_directory_path() / "zml-runtime-XXXXXX").string();
        check(mkdtemp(path.data()), "Create isolated storage");
        return path;
    }
    fs::path root = directory();
    fs::path file;
    App app{{}, root / "sessions"};
    EnvTime now{10s};
    std::string original;

    explicit Bench(const LabSession& setup) : file(root / "sessions" / (setup.id + ".zml"))
    {
        check(SessionStore(root / "sessions").create(setup) == SessionResult::ok, "Save test bench");
        original = bytes();
        keys({Key::two, Key::down, Key::enter, Key::enter});
    }
    ~Bench()
    {
        check(!original.empty() && bytes() == original, "Runtime preserves exact template bytes");
        fs::remove_all(root);
    }
    std::string bytes() const
    {
        std::ifstream input(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    }
    void keys(std::initializer_list<Key> sequence)
    {
        for (auto key : sequence) check(app.dispatch(key, now), "Expected runtime navigation");
    }
    const SessionRuntime& run() const
    {
        check(app.sessions().runtime(), "Runtime expected");
        return *app.sessions().runtime();
    }
    void start()
    {
        keys({Key::up, Key::enter});
        check(!app.sessions().runtime() && !app.sessions().explorer()->can_start(), "Readiness requires acknowledgement");
        keys({Key::enter});
        check(!app.sessions().runtime() && app.sessions().explorer()->can_start(), "Explicit start required");
        keys({Key::enter});
        check(run().page() == RuntimePage::workspace && app.wait_ms(now) == -1, "Start idle");
    }
    void advance(EnvTime end)
    {
        int steps = 0;
        while (auto due = run().wakeup()) {
            if (*due > end) break;
            check(++steps < 10000 && *due >= now, "Bounded monotonic scheduler");
            now = *due;
            app.tick(now);
        }
        now = end;
    }
};

void gates()
{
    LabSession setup{id(0), "Optional only", {{id(1), "m5stack.env-ii", grove, false, {}}}};
    Bench b(setup);
    b.keys({Key::down, Key::enter});
    check(!b.app.dispatch(Key::enter) && !b.app.sessions().runtime(), "No scenario");
    b.keys({Key::back, Key::up, Key::enter, Key::down, Key::enter, Key::up, Key::enter, Key::enter});
    check(!b.app.dispatch(Key::enter) && !b.app.sessions().runtime(), "Zero usable mocks after Continue anyway");

    SessionExplorer explorer(setup);
    check(explorer.apply_scenario(ExplorerScenario::all_present) &&
          explorer.handle(Key::down, b.now) && explorer.handle(Key::enter, b.now) &&
          explorer.handle(Key::enter, b.now) && explorer.can_start(), "Valid summary");
    check(explorer.observe(id(1), Availability::missing) && !explorer.can_start() &&
          !explorer.observe(id(1), Availability::local_mock), "Changes invalidate acceptance and cannot bypass a route");

    setup.instances[0].required = true;
    Bench required(setup);
    required.keys({Key::enter, Key::down, Key::down, Key::enter, Key::up, Key::enter});
    check(!required.app.dispatch(Key::enter) && !required.app.sessions().runtime(), "Required missing");
}

void lifecycle()
{
    Bench b({id(0), "Nested", {
        {id(1), "m5stack.env-ii", {RouteKind::parent, id(3), 2}, true, {1, "graph=pressure"}},
        {id(2), "m5stack.env-ii", grove, false, {1, "graph=humidity"}},
        {id(3), "m5stack.pahub-2-1", grove, true, {1, "mask=3f"}},
        {id(4), "m5stack.env-ii", grove, true, {8, {"\0\xff", 2}}},
        {id(5), "future.module", ext, false, {42, "opaque"}},
        {id(6), "m5stack.rgb", grove, false, {1, "led=red"}},
    }});
    b.keys({Key::enter, Key::enter});
    b.start();
    const auto& run = b.run();
    check(run.available() == 4 && run.row(0).node.id == id(2) && run.row(2).node.id == id(1),
          "Topology order retains stable identities");
    const auto& a = *run.row(0).env();
    const auto& c = *run.row(2).env();
    check(a.metric == EnvMetric::humidity && c.metric == EnvMetric::pressure &&
          run.row(3).env()->metric == EnvMetric::temperature, "Supported graphs and opaque fallback");
    b.keys({Key::enter, Key::left, Key::enter, Key::backspace});
    check(b.app.wait_ms(b.now) == 0 && run.focus() == 0, "Workspace preserves sampling and selection");
    b.advance(b.now + 1100ms);
    check(a.session.history().size() == 2 && c.session.history().empty(), "Background history isolated");
    b.keys({Key::down, Key::enter});
    const auto& hub = std::get<PaHubMock>(run.row(1).unit()->state());
    check(hub.mask() == 0x3f, "Start with the saved six-bit mask");
    b.keys({Key::enter, Key::back, Key::down, Key::enter, Key::enter});
    check(hub.mask() == 0x3e && run.available() == 4, "PaHub controls isolated");
    b.advance(b.now + 1200ms);
    check(a.session.history().size() == 3 && c.session.history().size() == 2 &&
          a.metric == EnvMetric::temperature && c.metric == EnvMetric::pressure, "Independent clocks and graphs");
    b.keys({Key::enter, Key::back, Key::right, Key::down});
    check(run.focus() == 4 && !b.app.dispatch(Key::enter), "Unknown type stays unavailable");
    b.keys({Key::down});
    check(!b.app.dispatch(Key::enter) && !run.row(4).unit() && !run.row(5).unit(),
          "Unknown and legacy rows have no model");
    b.keys({Key::backspace});
    check(!run.confirm_stop(), "Cancel is default");
    b.advance(b.now + 1s);
    b.keys({Key::enter, Key::left, Key::enter});
    check(a.session.history().size() == 4 && c.session.history().size() == 2 &&
          c.session.state() == EnvState::paused && a.session.reading(a.metric).value, "Cancel preserves all state");
    b.keys({Key::back, Key::up, Key::enter, Key::down, Key::back, Key::enter, Key::down, Key::enter});
    check(!b.app.sessions().runtime() && b.app.wait_ms(b.now) == -1 && !b.app.tick(b.now + 1h) &&
          b.app.sessions().explorer()->page() == ExplorerPage::topology &&
          b.app.sessions().explorer()->counts().available == 4, "Stop releases deadlines and preserves observations");
    b.keys({Key::enter, Key::enter, Key::enter});
    check(b.run().row(0).env()->session.history().empty() && b.run().row(0).env()->metric == EnvMetric::humidity &&
          b.app.wait_ms(b.now) == -1, "Restart fresh");
}

void timed_units()
{
    Bench b({id(0), "Timed", {
        {id(1), "m5stack.lora-1262", ext, true, {1, "bw=500"}},
        {id(2), "m5stack.flashlight-aw3641", {}, true, {1, "light=flash"}},
        {id(3), "m5stack.dual-button", {}, true, {}},
        {id(4), "m5stack.rgb", {}, true, {1, "led=blue"}},
        {id(5), "m5stack.rgb", {}, true, {}},
        {id(6), "m5stack.infrared", {}, true, {}},
    }});
    b.keys({Key::enter, Key::enter});
    check(b.app.sessions().explorer()->readiness() == ExplorerReadiness::blocked, "Unassigned by default");
    for (int i = 0; i < 5; ++i) {
        b.keys({Key::down, Key::enter, Key::enter, Key::left, Key::left, Key::enter, Key::back});
    }
    b.keys({Key::up, Key::up, Key::up, Key::up, Key::up});
    b.start();
    auto unit = [&](int row) -> const UnitMock& { return *b.run().row(row).unit(); };
    const auto& radio = std::get<LoraMock>(unit(0).state());
    const auto& flash = std::get<FlashLightMock>(unit(1).state());
    const auto& dual = std::get<DualButtonMock>(unit(2).state());
    const auto& ir = std::get<InfraredMock>(unit(5).state());
    check(!dual.buttons()[0].pressed && !dual.buttons()[1].pressed && !ir.transmit() &&
          !ir.frame().size && ir.status() == InfraredMock::Status::ready, "Button and infrared defaults");
    check(radio.bandwidth() == 500 && flash.mode() == FlashMode::flash &&
          flash.light() == LightState::off && !flash.requested_on() &&
          std::get<RgbMock>(unit(3).state()).draft().color == 0x0000ff, "Plans select idle modes and a Blue draft");
    b.keys({Key::enter, Key::down, Key::down, Key::down, Key::enter, Key::back,
            Key::down, Key::enter, Key::down, Key::enter, Key::back,
            Key::down, Key::enter, Key::enter});
    check(b.app.wait_ms(b.now) == 100, "Visible held button refresh");
    b.keys({Key::back, Key::right, Key::enter, Key::down, Key::right});
    check(b.app.wait_ms(b.now) == 220, "Earliest remaining deadline");
    b.now += 220ms;
    check(!b.app.tick(b.now) && flash.light() == LightState::reduced && b.app.wait_ms(b.now) == 30,
          "Hidden FlashLight completes without repaint");
    b.now += 30ms;
    check(!b.app.tick(b.now) && radio.counters().tx == 1 && b.app.wait_ms(b.now) == -1, "Hidden TX completed");
    b.keys({Key::back, Key::down, Key::enter});
    check(std::get<RgbMock>(unit(3).state()).draft().color == 0xffffff &&
          std::get<RgbMock>(unit(4).state()).draft().color == 0 &&
          unit(3).row() == 1 && unit(4).row() == 0, "Independent drafts and selected fields");
    b.keys({Key::back, Key::up, Key::up, Key::enter});
    check(dual.buttons()[0].held == 250ms, "Held duration restored");
    b.keys({Key::back, Key::up, Key::up, Key::enter, Key::enter, Key::back, Key::back, Key::down, Key::enter});
    check(!b.app.sessions().runtime() && b.app.wait_ms(b.now) == -1, "Stop cancels pending TX");
}

template<class Model>
const Model& model(const SessionRuntime& run, int row)
{
    check(run.row(row).unit(), "Available unit expected");
    return std::get<Model>(run.row(row).unit()->state());
}

void led_settings(ModuleConfiguration config, int preset)
{
    Bench b({id(0), "Indicators", {
        {id(1), "m5stack.joystick2", grove, true, config},
        {id(2), "m5stack.scroll", grove, true, config},
        {id(3), "m5stack.step16", grove, true, config},
        {id(4), "m5stack.bytebutton", grove, true, config},
        {id(5), "m5stack.rgb", {}, true, config},
    }});
    b.keys({Key::enter, Key::enter, Key::right, Key::down, Key::enter, Key::enter,
            Key::left, Key::left, Key::enter, Key::back, Key::left});
    b.start();
    const auto& run = b.run();
    const auto color = unit_presets[preset].color;
    const auto& joy = model<JoystickMock>(run, 0);
    const auto& scroll = model<ScrollMock>(run, 1);
    const auto& step = model<Step16Mock>(run, 2);
    check(joy.preset() == preset && joy.color() == color && joy.reading() && !joy.reading()->pressed &&
          joy.reading()->x == 32768 && joy.reading()->y == 32768, "Joystick LED and centered input");
    check(scroll.preset() == preset && scroll.color() == color && scroll.position() == 0 &&
          !scroll.pressed() && !scroll.movement(), "Scroll LED and initial readings");
    check(step.preset() == preset && step.indicator() == ((color & 0xfefefe) >> 1) &&
          step.led_level() == 50 && step.display_level() == 50 && step.display() && !step.position(),
          "Step16 indicator at original brightness");
    b.keys({Key::right, Key::enter, Key::down, Key::down});
    const auto& buttons = model<ByteButtonMock>(run, 3);
    for (int i = 0; i < ByteButtonMock::leds; ++i) {
        check(buttons.led() == i && buttons.pixel().preset == preset && buttons.pixel().level == 255 &&
              buttons.preview(i) == color && buttons.pressed() == 0, "All nine ByteButton LEDs");
        b.keys({Key::right});
    }
    b.keys({Key::down, Key::right, Key::up, Key::left});
    check(buttons.preview(0) != color && buttons.preview(8) == color, "Independent ByteButton LEDs");
    b.keys({Key::back, Key::down, Key::enter});
    const auto& rgb = model<RgbMock>(run, 4);
    for (int i = 0; i < RgbMock::leds; ++i) {
        check(rgb.led() == i && rgb.preview() == color && rgb.draft().level == 255 && !rgb.applied()[i],
              "RGB plan seeds drafts only");
        b.keys({Key::right});
    }
    b.keys({Key::down, Key::right, Key::down, Key::down, Key::down, Key::down, Key::left, Key::down});
    check(!rgb.applied()[0] && rgb.draft().level == 254, "Edited RGB draft waits for Apply");
    b.keys({Key::enter});
    check(rgb.applied()[0] == rgb.preview() && !rgb.applied()[1] && !rgb.applied()[2], "Apply selected pixel");
    b.keys({Key::up, Key::up, Key::up, Key::up, Key::up, Key::up, Key::right});
    check(rgb.draft().color == color && rgb.draft().level == 255, "Independent RGB drafts");
}

void expansion_settings(ModuleConfiguration io, ExtMode mode, ModuleConfiguration light, FlashMode flash_mode,
                        ModuleConfiguration bw, unsigned khz)
{
    Bench b({id(0), "Expansion", {
        {id(1), "m5stack.ext-io2", grove, true, io},
        {id(2), "m5stack.lora-1262", ext, true, bw},
        {id(3), "m5stack.flashlight-aw3641", {}, true, light},
    }});
    b.keys({Key::enter, Key::enter, Key::down, Key::down, Key::enter, Key::enter,
            Key::left, Key::left, Key::enter, Key::back, Key::up, Key::up});
    b.start();
    const auto& extio = model<ExtIoMock>(b.run(), 0);
    for (const auto& ch : extio.channels()) {
        check(ch.mode == mode && ch.draft_mode == mode && !ch.stimulus && !ch.draft && !ch.applied,
              "EXT.IO2 initializes all modes without applying outputs");
    }
    const auto& radio = model<LoraMock>(b.run(), 1);
    const auto& c = radio.counters();
    check(radio.bandwidth() == khz && radio.radio() == LoraMock::Radio::idle && !radio.packet() &&
          !radio.gnss() && !c.tx && !c.rx && !c.timeouts && !c.errors && !radio.wakeup(), "Idle radio and GNSS");
    const auto& flash = model<FlashLightMock>(b.run(), 2);
    check(flash.mode() == flash_mode && !flash.requested_on() && flash.light() == LightState::off &&
          !flash.wakeup() && !b.app.tick(b.now + 1h), "No automatic light or scheduled action");
    b.keys({Key::enter, Key::down, Key::right});
    check(extio.channel().mode == mode && extio.channel().draft_mode != mode, "Mode edit remains a draft");
    b.keys({Key::enter, Key::up, Key::left});
    check(extio.channels()[0].mode != mode && extio.selected() == 7 && extio.channel().mode == mode &&
          extio.channel().draft_mode == mode, "Independent channel modes");
    b.keys({Key::back, Key::down, Key::enter, Key::down, Key::down, Key::down, Key::down,
            Key::down, Key::down, Key::enter});
    check(radio.bandwidth() == 125 && extio.channels()[0].mode != mode, "Radio reset stays local");
}

void plans()
{
    for (auto type : {"m5stack.ext-io2", "m5stack.flashlight-aw3641", "m5stack.lora-1262"}) {
        const LabInstance item{id(1), type, {}, true, {}};
        check(std::holds_alternative<std::monostate>(instance_unit_setting(item)), "Empty selection has no plan");
    }
    const LabInstance hub{id(1), "m5stack.pahub-2-1", grove, true, {}};
    check(std::get<PaHubMask>(instance_unit_setting(hub)).bits == 0, "Empty mask decodes as zero");
    for (int i = 0; i < static_cast<int>(unit_presets.size()); ++i)
        led_settings({1, "led=" + std::string(unit_presets[i].token)}, i);
    led_settings({}, 0);
    led_settings({1, "led=Blue"}, 0);
    led_settings({1, {"led=red\0", 8}}, 0);
    led_settings({2, "led=red"}, 0);
    led_settings({1, "bw=500"}, 0);
    expansion_settings({}, ExtMode::input, {}, FlashMode::torch, {}, 125);
    expansion_settings({1, "io=input"}, ExtMode::input, {1, "light=torch"}, FlashMode::torch, {1, "bw=125"}, 125);
    expansion_settings({1, "io=output"}, ExtMode::output, {1, "light=flash"}, FlashMode::flash, {1, "bw=250"}, 250);
    expansion_settings({1, "io=adc"}, ExtMode::adc, {}, FlashMode::torch, {1, "bw=500"}, 500);
    expansion_settings({1, "io=servo"}, ExtMode::servo, {}, FlashMode::torch, {}, 125);
    expansion_settings({1, "io=rgb"}, ExtMode::rgb, {}, FlashMode::torch, {}, 125);
    expansion_settings({1, "io=pwm"}, ExtMode::pwm, {}, FlashMode::torch, {}, 125);
    expansion_settings({2, "io=adc"}, ExtMode::input, {2, "light=flash"}, FlashMode::torch, {2, "bw=500"}, 125);
    expansion_settings({1, "io=ADC"}, ExtMode::input, {1, "light=flash "}, FlashMode::torch, {1, "bw=0500"}, 125);
    expansion_settings({1, "led=blue"}, ExtMode::input, {1, "io=rgb"}, FlashMode::torch, {1, "light=flash"}, 125);

    auto mask = [](ModuleConfiguration config, unsigned expected) {
        LabSession setup{id(0), "Nested masks", {
            {id(1), "m5stack.step16", {RouteKind::parent, id(2), 5}, false, {1, "led=red"}},
            {id(2), "m5stack.pahub-2-1", {RouteKind::parent, id(3), 0}, false, config},
            {id(3), "m5stack.pahub-2-1", grove, false, {1, "mask=00"}},
            {id(4), "m5stack.step16", grove, true, {1, "led=blue"}},
        }};
        SessionExplorer explorer(setup);
        check(explorer.apply_scenario(ExplorerScenario::all_present), "Nested scenario");
        SessionRuntime run(setup, explorer);
        check(run.available() == 4 && model<PaHubMock>(run, 0).mask() == 0 &&
              model<PaHubMock>(run, 1).mask() == expected && run.row(2).saved_index == 0 &&
              run.row(2).node.id == id(1) && model<Step16Mock>(run, 2).indicator() == 0x7f0000 &&
              model<Step16Mock>(run, 3).indicator() == 0x00007f, "Masks never gate reordered children");
        check(explorer.observe(id(3), Availability::missing), "Missing root hub");
        SessionRuntime missing(setup, explorer);
        check(missing.available() == 1 && !missing.row(0).unit() && !missing.row(1).unit() &&
              !missing.row(2).unit() && missing.row(3).unit(), "No models behind missing hub");
    };
    constexpr auto hex = "0123456789abcdef";
    for (unsigned i = 0; i < 64; ++i) mask({1, std::string("mask=") + hex[i / 16] + hex[i % 16]}, i);
    mask({}, 0);
    mask({2, "mask=3f"}, 0);
    for (auto bad : {"mask=3F", "mask=40", "mask=1", "mask=001", "mask=zz", "led=red"}) mask({1, bad}, 0);
}

void catalog()
{
    LabSession setup{id(0), "All modules", {}};
    int n = 0;
    for (const auto& module : modules) {
        PlannedRoute route = grove;
        switch (module.type) {
        case ModuleType::lora: route = ext; break;
        case ModuleType::flashlight:
        case ModuleType::infrared:
        case ModuleType::dual_button:
        case ModuleType::rgb: route = {}; break;
        default: break;
        }
        setup.instances.push_back({id(++n), std::string(module.id), route, false, {}});
    }
    Bench b(setup);
    b.keys({Key::enter, Key::down, Key::enter});
    b.start();
    check(!b.app.dispatch(Key::enter) && !b.run().row(0).unit() && !b.run().row(0).env() &&
          b.run().row(0).status() == "Missing", "Optional missing cannot open");
    b.keys({Key::back, Key::down, Key::enter});
    check(b.app.sessions().explorer()->node(0).observation == Availability::missing, "Preserve missing observation");
    b.keys({Key::up, Key::enter, Key::up, Key::enter});
    for (int i = 0; i < n; ++i) {
        if (i) b.keys({Key::down});
        if (b.app.sessions().explorer()->node(b.app.sessions().explorer()->ordered_index(i)).allows_local_mock)
            b.keys({Key::enter, Key::enter, Key::left, Key::left, Key::enter, Key::back});
    }
    for (int i = 1; i < n; ++i) b.keys({Key::up});
    b.start();
    check(b.run().available() == n, "All catalog types usable");
    Frame frame;
    for (int i = 0; i < n; ++i) {
        if (i) b.keys({Key::down});
        b.keys({Key::enter});
        const auto& row = b.run().row(i);
        const auto& module = modules[row.saved_index];
        if (module.type == ModuleType::envii) {
            check(row.env() && row.env()->metric == EnvMetric::temperature, "Default temperature");
        } else {
            check(row.unit() && row.unit()->state().index() == UnitMock(module.type).state().index(),
                  "Exact catalog mock");
        }
        render(b.app, frame);
        b.keys({Key::back});
    }
}

void maximum()
{
    LabSession setup{"00000000000000000000000000000001", "Maximum", {}};
    for (int i = 0; i < 16; ++i) setup.instances.push_back({id(i), "m5stack.env-ii", grove, true, {}});
    Bench b(setup);
    b.keys({Key::enter, Key::enter});
    b.start();
    for (int i = 0; i < 16; ++i) {
        if (i) b.keys({Key::down});
        b.keys({Key::enter, Key::enter, Key::back});
        check(b.run().focus() == i && b.run().row(i).node.id == id(i), "Page identity");
    }
    b.advance(b.now + 302s);
    for (int i = 0; i < 16; ++i) {
        check(b.run().row(i).env()->session.history().size() == env_capacity, "Bounded full histories");
    }
    b.now += 1h;
    b.app.tick(b.now);
    check(b.app.wait_ms(b.now) > 0, "No unbounded catch-up");
    // Destroy the app while all sixteen instances are running.
}

} // namespace

int main()
{
    gates();
    lifecycle();
    timed_units();
    plans();
    catalog();
    maximum();
}

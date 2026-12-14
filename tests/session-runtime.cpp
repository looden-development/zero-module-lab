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
    check(hub.mask() == 0, "Mask plan ignored");
    b.keys({Key::enter, Key::back, Key::down, Key::enter, Key::enter});
    check(hub.mask() == 1 && run.available() == 4, "PaHub controls isolated");
    b.advance(b.now + 1200ms);
    check(a.session.history().size() == 3 && c.session.history().size() == 2 &&
          a.metric == EnvMetric::temperature && c.metric == EnvMetric::pressure, "Independent clocks and graphs");
    b.keys({Key::enter, Key::back, Key::right, Key::down});
    check(run.focus() == 4 && !b.app.dispatch(Key::enter), "Unknown type stays unavailable");
    b.keys({Key::down});
    check(!b.app.dispatch(Key::enter), "Legacy route stays unavailable");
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
    check(radio.bandwidth() == 125 && flash.mode() == FlashMode::torch, "Offline plans ignored");
    b.keys({Key::enter, Key::down, Key::down, Key::down, Key::enter, Key::back,
            Key::down, Key::enter, Key::right, Key::down, Key::enter, Key::back,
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
    check(std::get<RgbMock>(unit(3).state()).draft().color == 0xff0000 &&
          std::get<RgbMock>(unit(4).state()).draft().color == 0 &&
          unit(3).row() == 1 && unit(4).row() == 0, "Independent drafts and selected fields");
    b.keys({Key::back, Key::up, Key::up, Key::enter});
    check(dual.buttons()[0].held == 250ms, "Held duration restored");
    b.keys({Key::back, Key::up, Key::up, Key::enter, Key::enter, Key::back, Key::back, Key::down, Key::enter});
    check(!b.app.sessions().runtime() && b.app.wait_ms(b.now) == -1, "Stop cancels pending TX");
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
    check(!b.app.dispatch(Key::enter) && b.run().row(0).status() == "Missing", "Optional missing cannot open");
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
    catalog();
    maximum();
}

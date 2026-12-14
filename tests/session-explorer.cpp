#include "app.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sys/stat.h>

namespace {

using namespace zml;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
constexpr ExplorerTime start{10s};

void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

std::string id(char value) { return std::string(32, value); }

LabSession bench()
{
    // Saved order intentionally puts children before their hubs.
    return {id('a'), "Workshop bench", {
        {id('1'), "m5stack.env-ii", {RouteKind::parent, id('3'), 0}, false, {1, "graph=pressure"}},
        {id('2'), "m5stack.env-ii", {RouteKind::parent, id('4'), 5}, true, {9, {"\0\xff", 2}}},
        {id('3'), "m5stack.pahub-2-1", {RouteKind::grove, {}, {}}, true, {}},
        {id('4'), "m5stack.pahub-2-1", {RouteKind::parent, id('3'), 3}, true, {}},
        {id('5'), "m5stack.lora-1262", {RouteKind::ext, {}, {}}, false, {}},
    }};
}

void policy_and_dependencies()
{
    const auto setup = bench();
    check(encode_session(setup).has_value(), "Nested Explorer fixture is structurally valid");
    SessionExplorer explorer(setup);
    check(explorer.counts().total == 5 && explorer.counts().available == 0 &&
          explorer.counts().unknown_observations == 5 && !explorer.scenario() &&
          explorer.readiness() == ExplorerReadiness::not_run && !explorer.wakeup(),
          "Explorer starts with only an offline plan and Unknown observations");
    check(explorer.ordered_index(0) == 2 && explorer.ordered_index(1) == 0 &&
          explorer.ordered_index(2) == 3 && explorer.ordered_index(3) == 1 &&
          explorer.node(1).parent == 3 && explorer.node(1).depth == 2,
          "Stable-ID traversal is parent-first even when saved order is not");

    check(explorer.apply_scenario(ExplorerScenario::all_present) &&
          explorer.counts().available == 5 && explorer.readiness() == ExplorerReadiness::ready,
          "All-present plan is simulated ready");
    check(explorer.apply_scenario(ExplorerScenario::optional_missing) &&
          explorer.node(0).effective == Availability::missing && explorer.node(1).effective == Availability::present &&
          explorer.counts().optional_unavailable == 1 && explorer.counts().required_unavailable == 0 &&
          explorer.readiness() == ExplorerReadiness::optional_gap, "Same-type instances remain independent");
    check(explorer.apply_scenario(ExplorerScenario::required_missing) &&
          explorer.node(1).effective == Availability::missing && explorer.node(0).effective == Availability::present &&
          explorer.counts().required_unavailable == 1 && explorer.readiness() == ExplorerReadiness::blocked,
          "Stored Required flag prevents continuation");
    check(explorer.apply_scenario(ExplorerScenario::hub_unavailable) &&
          explorer.node(2).observation == Availability::unreachable &&
          explorer.node(1).observation == Availability::present && explorer.node(1).effective == Availability::unreachable &&
          explorer.node(3).effective == Availability::unreachable && explorer.node(4).effective == Availability::present,
          "Hub outage propagates across both tiers without changing descendant observations");
    check(explorer.observe(id('1'), Availability::missing) && explorer.node(0).effective == Availability::missing &&
          explorer.observe(id('3'), Availability::present) && explorer.node(1).effective == Availability::present &&
          explorer.node(0).effective == Availability::missing && explorer.scenario() == ExplorerScenario::custom,
          "Recovery restores Present descendants but preserves an explicit Missing");
    check(explorer.observe(id('4'), Availability::unknown) && explorer.node(1).effective == Availability::unknown &&
          explorer.node(1).observation == Availability::present && explorer.counts().unknown_observations == 1 &&
          explorer.readiness() == ExplorerReadiness::blocked, "An Unknown hub cannot prove reachability");
    check(explorer.apply_scenario(ExplorerScenario::custom) && explorer.node(3).observation == Availability::unknown &&
          !explorer.observe(id('9'), Availability::present), "Custom preserves values and rejects absent IDs");
}

void empty_and_legacy()
{
    const LabSession empty{id('a'), "Empty", {}};
    SessionExplorer no_nodes(empty);
    check(no_nodes.readiness() == ExplorerReadiness::empty && no_nodes.page_count() == 0 &&
          !no_nodes.apply_scenario(ExplorerScenario::all_present), "Empty setup is not ready");
    const LabSession setup{id('a'), "Legacy plans", {
        {id('1'), "m5stack.pahub-2-1", {}, false, {66, {"\0\xff", 2}}},
        {id('2'), "m5stack.env-ii", {RouteKind::parent, id('1'), 5}, true, {}},
        {id('3'), "m5stack.rgb", {RouteKind::grove, {}, {}}, false, {}},
        {id('4'), "future.sensor", {RouteKind::ext, {}, {}}, false, {88, {"\xff\0", 2}}},
        {id('5'), "m5stack.env-ii", {RouteKind::parent, id('1'), 6}, true, {}},
        {id('6'), "m5stack.env-ii", {RouteKind::parent, id('1'), {}}, true, {}},
    }};
    const auto bytes = encode_session(setup);
    check(bytes.has_value(), "Legacy channels still load in format v1");
    SessionExplorer explorer(setup);
    check(explorer.apply_scenario(ExplorerScenario::all_present) && explorer.counts().topology_warnings == 6 &&
          explorer.counts().available == 0 && explorer.counts().required_unavailable == 3 &&
          explorer.node(0).plan == ExplorerPlan::unassigned &&
          explorer.node(1).plan == ExplorerPlan::supported && !explorer.node(1).path_supported &&
          explorer.node(1).observation == Availability::present && explorer.node(1).effective == Availability::unreachable &&
          explorer.node(2).plan == ExplorerPlan::legacy && explorer.node(4).plan == ExplorerPlan::legacy &&
          explorer.node(5).plan == ExplorerPlan::legacy, "Plan validity is separate from simulated observations");
    check(!explorer.observe(id('4'), Availability::present) && !explorer.node(3).known &&
          explorer.node(3).observation == Availability::unknown && explorer.node(3).effective == Availability::unknown &&
          encode_session(setup) == bytes, "Unknown type stays Unknown and opaque records are untouched");

    auto only_optional = bench();
    only_optional.instances.resize(1);
    only_optional.instances[0].route = {RouteKind::grove, {}, {}};
    SessionExplorer optional(only_optional);
    check(!optional.apply_scenario(ExplorerScenario::required_missing) &&
          !optional.apply_scenario(ExplorerScenario::hub_unavailable) && !optional.scenario(),
          "Inapplicable scenarios do not fabricate observations");
    check(optional.apply_scenario(ExplorerScenario::optional_missing) &&
          optional.readiness() == ExplorerReadiness::optional_gap &&
          !optional.apply_scenario(ExplorerScenario::required_missing) &&
          optional.node(0).observation == Availability::missing, "Rejected scenario preserves prior state");
}

void pagination()
{
    LabSession setup{"00000000000000000000000000000001", "Deep bench", {}};
    constexpr std::string_view ids = "0123456789abcdef";
    for (std::size_t n = 0; n < session_instance_limit; ++n) {
        setup.instances.push_back({id(ids[n]), n == ids.size() - 1 ? "m5stack.env-ii" : "m5stack.pahub-2-1",
            n ? PlannedRoute{RouteKind::parent, id(ids[n - 1]), 5} : PlannedRoute{RouteKind::grove, {}, {}},
            true, {}});
    }
    check(encode_session(setup).has_value(), "Maximum-depth 16-instance fixture");
    SessionExplorer explorer(setup);
    check(explorer.page_count() == 6 && explorer.node(15).depth == 15 &&
          explorer.apply_scenario(ExplorerScenario::all_present) && explorer.counts().available == 16 &&
          explorer.observe(id('0'), Availability::missing) && explorer.node(15).effective == Availability::unreachable,
          "Reads and evaluates the entire maximum-depth topology");
    check(explorer.handle(Key::down, start), "Readiness follows scenario action");
    std::set<std::string_view> visited;
    for (std::size_t n = 0; n < session_instance_limit; ++n) {
        check(explorer.handle(Key::down, start) && explorer.handle(Key::enter, start) &&
              explorer.page() == ExplorerPage::instance, "Every instance is inspectable");
        visited.insert(explorer.node(explorer.inspected()).id);
        check(explorer.back(start) && explorer.page() == ExplorerPage::topology, "Back restores focus");
    }
    check(visited.size() == session_instance_limit && explorer.page_index() == 5 &&
          !explorer.handle(Key::down, start) && !explorer.handle(Key::right, start) &&
          explorer.handle(Key::left, start) && explorer.page_index() == 4, "Page and row navigation remain bounded");
}

void workflow()
{
    auto name = (fs::temp_directory_path() / "zml-explorer-XXXXXX").string();
    check(mkdtemp(name.data()) != nullptr, "Create isolated Explorer test storage");
    struct Cleanup {
        fs::path directory;
        ~Cleanup() { std::error_code error; fs::remove_all(directory, error); }
    } temp{name};
    const auto dir = temp.directory / "sessions";
    const auto setup = bench();
    const auto file = dir / (setup.id + ".zml");
    const SessionStore store(dir);
    check(store.create(setup) == SessionResult::ok, "Store Explorer test setup");
    const auto read = [&] {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    struct stat before{}, after{};
    check(stat(file.c_str(), &before) == 0, "Identify original file");
    const auto bytes = read();
    App app({}, dir);
    auto keys = [&](std::initializer_list<Key> sequence) {
        for (const auto key : sequence) check(app.dispatch(key, start), "Explorer workflow handles the expected key");
    };
    auto explorer = [&]() -> const SessionExplorer& {
        check(app.sessions().page() == SessionPage::explorer && app.sessions().explorer(), "Explorer is open");
        return *app.sessions().explorer();
    };
    keys({Key::two, Key::down, Key::enter, Key::enter});
    check(app.wait_ms(start) == -1 && !app.tick(start + 1s), "Fresh topology is idle");
    keys({Key::down, Key::enter});
    check(explorer().readiness() == ExplorerReadiness::not_run && !app.dispatch(Key::enter, start),
          "Cannot continue prior to running a scenario");
    keys({Key::back, Key::up, Key::enter, Key::enter});
    keys({Key::up, Key::enter, Key::enter});
    check(explorer().page() == ExplorerPage::summary && explorer().readiness() == ExplorerReadiness::ready,
          "Continue opens a summary only");
    keys({Key::back, Key::back, Key::up, Key::enter, Key::down, Key::enter});
    check(app.wait_ms(start) == 500 && !app.tick(start + 499ms) && app.tick(start + 500ms) &&
          !explorer().pulse_bright() && app.wait_ms(start + 500ms) == 500, "Only visible Missing icons pulse at 1 Hz");
    keys({Key::right});
    check(app.wait_ms(start) == -1 && !app.tick(start + 1s), "Paging past Missing cancels the pulse");
    keys({Key::left, Key::down, Key::enter});
    check(explorer().inspected() == 0 && app.wait_ms(start) == -1 && !app.wants_text(),
          "Inspect is read-only and stops the pulse");
    keys({Key::enter, Key::left, Key::backspace});
    check(explorer().page() == ExplorerPage::instance && explorer().node(0).observation == Availability::missing,
          "Cancelling a transient edit preserves observation");
    keys({Key::enter, Key::left, Key::enter});
    check(explorer().node(0).observation == Availability::present &&
          explorer().scenario() == ExplorerScenario::custom, "Confirm changes only the transient observation");
    keys({Key::enter, Key::right, Key::enter, Key::back, Key::up, Key::up, Key::enter, Key::enter});
    check(explorer().page() == ExplorerPage::summary && explorer().readiness() == ExplorerReadiness::optional_gap,
          "Continue anyway opens the summary with optional gaps intact");
    keys({Key::back, Key::back, Key::up, Key::enter, Key::down, Key::enter, Key::up, Key::enter});
    check(explorer().readiness() == ExplorerReadiness::blocked && !app.dispatch(Key::enter, start),
          "Required Missing blocks summary");
    keys({Key::back, Key::right});
    check(app.wait_ms(start) == 500, "Missing on later page schedules animation");
    keys({Key::enter});
    check(explorer().inspected() == 1 && !app.wants_text() && app.wait_ms(start) == -1,
          "Unsupported saved configuration is inspectable without activity");
    keys({Key::back, Key::backspace});
    check(app.sessions().page() == SessionPage::details && !app.sessions().explorer() &&
          app.wait_ms(start) == -1 && !app.tick(start + 2s), "Exiting releases live UI state and clock work");
    check(stat(file.c_str(), &after) == 0 && before.st_ino == after.st_ino &&
          read() == bytes && encode_session(store.load().records[0]) == bytes,
          "Opening, inspecting, editing mocks and summaries never rewrite persisted bytes, including opaque config");
    const auto original = setup;
    auto latest = setup;
    latest.instances[0].required = true;
    check(store.update(original, latest) == SessionResult::ok, "Simulate an external saved update");
    keys({Key::enter});
    check(explorer().node(0).required && !explorer().scenario() && explorer().counts().unknown_observations == 5,
          "Reopen reads the current saved setup with a fresh simulation");
    keys({Key::back});
    check(store.remove(latest) == SessionResult::ok, "Simulate external deletion");
    keys({Key::enter});
    check(!app.sessions().explorer() && app.sessions().page() == SessionPage::list &&
          app.sessions().result() == SessionResult::unavailable && !fs::exists(file),
          "A no-longer-readable setup cannot open stale data");
}

} // namespace

int main()
{
    policy_and_dependencies();
    empty_and_legacy();
    pagination();
    workflow();
}

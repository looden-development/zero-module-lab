#include "app.hpp"
#include <cassert>
#include <fstream>
#include <iterator>
using namespace zml;
int main(int argc, char** argv) {
    assert(argc == 3);
    std::ifstream in(argv[2], std::ios::binary);
    assert(in);
    const std::string bytes(std::istreambuf_iterator<char>(in), {});
    const auto inventory = SessionStore(argv[1]).load();
    assert(!inventory.unavailable && !inventory.skipped && inventory.records.size() == 1);
    const auto& setup = inventory.records.front();
    assert(encode_session(setup) == bytes && setup.name == "Explorer QA bench" && setup.instances.size() == 6);
    const auto id = [&](int index) { return setup.instances[index].id; };
    SessionExplorer explorer(setup);
    assert(explorer.page_count() == 2 && explorer.apply_scenario(ExplorerScenario::all_present));
    assert(explorer.counts().available == 6 && explorer.readiness() == ExplorerReadiness::ready);
    assert(explorer.apply_scenario(ExplorerScenario::optional_missing) && explorer.node(1).effective == Availability::missing);
    assert(explorer.readiness() == ExplorerReadiness::optional_gap);
    assert(explorer.apply_scenario(ExplorerScenario::required_missing) && explorer.node(0).effective == Availability::missing);
    assert(explorer.readiness() == ExplorerReadiness::blocked);
    assert(explorer.apply_scenario(ExplorerScenario::hub_unavailable) && explorer.node(0).observation == Availability::present);
    assert(explorer.node(0).effective == Availability::unreachable && explorer.observe(id(2), Availability::present));
    assert(explorer.readiness() == ExplorerReadiness::ready);
    std::ifstream later(argv[2], std::ios::binary);
    assert(std::string(std::istreambuf_iterator<char>(later), {}) == bytes);
}

#include "app.hpp"

#include <utility>

namespace zml {
namespace {
constexpr auto pulse_half_cycle = std::chrono::milliseconds(500);
bool unavailable(Availability value)
{
    return value == Availability::missing || value == Availability::unreachable;
}
}

SessionExplorer::SessionExplorer(const LabSession& setup)
    : size_(static_cast<int>(std::min(setup.instances.size(), session_instance_limit)))
{
    for (int i = 0; i < size_; ++i) {
        const auto& item = setup.instances[i];
        auto& node = nodes_[i];
        node.id = item.id;
        node.required = item.required;
        node.hub = item.type_id == session_hub_type;
        const auto* module = catalog_entry(item.type_id);
        node.known = module && module->type != ModuleType::catalog_only;
        node.plan = item.route.kind == RouteKind::unspecified ? ExplorerPlan::unassigned :
                    supported_session_route(setup, item) ? ExplorerPlan::supported : ExplorerPlan::legacy;
        node.allows_local_mock = node.plan == ExplorerPlan::unassigned && module &&
            (module->type == ModuleType::dual_button || module->type == ModuleType::rgb ||
             module->type == ModuleType::flashlight || module->type == ModuleType::infrared);
        if (item.route.kind == RouteKind::parent) {
            if (const auto* parent = find_instance(setup, item.route.parent_id)) {
                const auto index = parent - setup.instances.data();
                if (index < size_) node.parent = static_cast<int>(index);
            }
        }
    }
    int next = 0;
    // Host routes first, then legacy roots and the explicitly unassigned section.
    for (auto plan : {ExplorerPlan::supported, ExplorerPlan::legacy, ExplorerPlan::unassigned}) {
        for (int i = 0; i < size_; ++i) {
            if (nodes_[i].parent < 0 && nodes_[i].plan == plan) append_subtree(i, 0, next);
        }
    }
    for (int i = 0; i < size_; ++i) append_subtree(i, 0, next);
    evaluate();
}

void SessionExplorer::append_subtree(int index, int depth, int& next)
{
    if (visited_[index]) return;
    visited_[index] = true;
    nodes_[index].depth = depth;
    order_[next++] = index;
    for (int i = 0; i < size_; ++i) {
        if (nodes_[i].parent == index) append_subtree(i, depth + 1, next);
    }
}

void SessionExplorer::evaluate()
{
    if (page_ == ExplorerPage::summary) page_ = ExplorerPage::readiness;
    counts_ = {};
    counts_.total = size_;
    for (int i = 0; i < size_; ++i) {
        nodes_[i].path_supported = false;
        nodes_[i].effective = Availability::unknown;
    }
    for (int row = 0; row < size_; ++row) {
        auto& node = nodes_[order_[row]];
        const auto* parent = node.parent < 0 ? nullptr : &nodes_[node.parent];
        const auto parent_state = parent ? parent->effective : Availability::present;
        node.path_supported = node.plan == ExplorerPlan::supported && (!parent || parent->path_supported);
        if (node.known) {
            if (node.observation == Availability::local_mock) node.effective = Availability::present;
            else if (unavailable(node.observation)) node.effective = node.observation;
            else if (unavailable(parent_state)) node.effective = Availability::unreachable;
            else if (node.observation == Availability::present) {
                node.effective = node.path_supported ? parent_state : Availability::unreachable;
            }
        }
        if (node.effective == Availability::present) ++counts_.available;
        else if (node.required) ++counts_.required_unavailable;
        else ++counts_.optional_unavailable;
        if (node.observation == Availability::unknown) ++counts_.unknown_observations;
        if (!node.known || !node.path_supported) ++counts_.topology_warnings;
    }
}

int SessionExplorer::scenario_target(ExplorerScenario scenario) const
{
    for (int i = 0; i < size_; ++i) {
        const auto& node = nodes_[i];
        if (!node.known) continue;
        if (scenario == ExplorerScenario::optional_missing && !node.required) return i;
        if (scenario == ExplorerScenario::required_missing && node.required) return i;
        if (scenario == ExplorerScenario::hub_unavailable && node.hub) {
            for (int child = 0; child < size_; ++child) {
                if (nodes_[child].parent == i && nodes_[child].plan == ExplorerPlan::supported) return i;
            }
        }
    }
    return -1;
}

bool SessionExplorer::scenario_applies(ExplorerScenario scenario) const
{
    return scenario == ExplorerScenario::all_present || scenario == ExplorerScenario::custom ?
           std::any_of(nodes_.begin(), nodes_.begin() + size_, [](const auto& n) { return n.known; }) :
           scenario_target(scenario) >= 0;
}

bool SessionExplorer::apply_scenario(ExplorerScenario scenario)
{
    if (!scenario_applies(scenario)) return false;
    if (scenario != ExplorerScenario::custom) {
        for (int i = 0; i < size_; ++i) {
            nodes_[i].observation = nodes_[i].known ? Availability::present : Availability::unknown;
        }
        if (const int index = scenario_target(scenario); index >= 0) {
            nodes_[index].observation = scenario == ExplorerScenario::hub_unavailable ?
                                        Availability::unreachable : Availability::missing;
        }
    }
    scenario_ = scenario;
    evaluate();
    return true;
}

bool SessionExplorer::observe(std::string_view id, Availability observation)
{
    for (int i = 0; i < size_; ++i) {
        auto& node = nodes_[i];
        if (node.id != id || !node.known) continue;
        if (observation == Availability::local_mock && !node.allows_local_mock) return false;
        node.observation = observation;
        scenario_ = ExplorerScenario::custom;
        evaluate();
        return true;
    }
    return false;
}

ExplorerReadiness SessionExplorer::readiness() const
{
    if (!size_) return ExplorerReadiness::empty;
    if (!scenario_) return ExplorerReadiness::not_run;
    if (counts_.required_unavailable) return ExplorerReadiness::blocked;
    return counts_.optional_unavailable ? ExplorerReadiness::optional_gap : ExplorerReadiness::ready;
}

void SessionExplorer::update_pulse(ExplorerTime now)
{
    if (page_ == ExplorerPage::topology) {
        const int first = page_index() * explorer_page_rows;
        for (int i = first; i < std::min(first + explorer_page_rows, size_); ++i) {
            if (node(order_[i]).effective == Availability::missing) {
                if (!due_) due_ = now + pulse_half_cycle;
                return;
            }
        }
    }
    due_.reset();
    bright_ = true;
}

bool SessionExplorer::tick(ExplorerTime now)
{
    if (!due_ || now < *due_) return false;
    bright_ = !bright_;
    due_ = now + pulse_half_cycle;
    return true;
}

bool SessionExplorer::handle(Key key, ExplorerTime now)
{
    const int vertical = key == Key::up ? -1 : key == Key::down ? 1 : 0;
    const int horizontal = key == Key::left ? -1 : key == Key::right ? 1 : 0;
    bool changed = false;
    switch (page_) {
    case ExplorerPage::topology:
        if (vertical) {
            const int next = std::clamp(focus_ + vertical, 0, size_ + explorer_toolbar_rows - 1);
            changed = std::exchange(focus_, next) != next;
        } else if (horizontal && size_) {
            const int next = std::clamp(page_index() + horizontal, 0, page_count() - 1);
            if (next != page_index()) {
                focus_ = explorer_toolbar_rows + next * explorer_page_rows;
                changed = true;
            }
        } else if (key == Key::enter) {
            page_ = focus_ == 0 ? ExplorerPage::scenarios : focus_ == 1 ? ExplorerPage::readiness : ExplorerPage::instance;
            scenario_rejected_ = false;
            changed = true;
        }
        break;
    case ExplorerPage::scenarios:
        if (vertical) {
            const int next = std::clamp(scenario_focus_ + vertical, 0, static_cast<int>(explorer_scenarios.size()) - 1);
            changed = std::exchange(scenario_focus_, next) != next;
            if (changed) scenario_rejected_ = false;
        } else if (key == Key::enter) {
            scenario_rejected_ = !apply_scenario(static_cast<ExplorerScenario>(scenario_focus_));
            if (!scenario_rejected_) {
                page_ = ExplorerPage::topology;
                focus_ = explorer_toolbar_rows;
            }
            changed = true;
        }
        break;
    case ExplorerPage::instance:
        if (key == Key::enter && node(inspected()).known) {
            observation_draft_ = node(inspected()).observation;
            page_ = ExplorerPage::observation;
            changed = true;
        }
        break;
    case ExplorerPage::observation:
        if (horizontal) {
            const int count = static_cast<int>(availability_labels.size()) -
                              (node(inspected()).allows_local_mock ? 0 : 1);
            observation_draft_ = static_cast<Availability>((static_cast<int>(observation_draft_) + horizontal + count) % count);
            changed = true;
        } else if (key == Key::enter) {
            observe(node(inspected()).id, observation_draft_);
            page_ = ExplorerPage::instance;
            changed = true;
        }
        break;
    case ExplorerPage::readiness:
        if (key == Key::enter && (readiness() == ExplorerReadiness::ready || readiness() == ExplorerReadiness::optional_gap)) {
            page_ = ExplorerPage::summary;
            changed = true;
        }
        break;
    case ExplorerPage::summary: break;
    }
    if (changed) update_pulse(now);
    return changed;
}

bool SessionExplorer::back(ExplorerTime now)
{
    switch (page_) {
    case ExplorerPage::topology: return false;
    case ExplorerPage::observation: page_ = ExplorerPage::instance; break;
    case ExplorerPage::summary: page_ = ExplorerPage::readiness; break;
    default: page_ = ExplorerPage::topology; break;
    }
    update_pulse(now);
    return true;
}

} // namespace zml

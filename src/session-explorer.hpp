#pragma once

#include "lab-sessions.hpp"

#include <algorithm>
#include <array>
#include <chrono>

namespace zml {

enum class Key;
using ExplorerTime = std::chrono::steady_clock::time_point;
enum class Availability { unknown, present, missing, unreachable, local_mock };
enum class ExplorerPlan { supported, unassigned, legacy };
enum class ExplorerScenario { all_present, optional_missing, required_missing, hub_unavailable, custom };
enum class ExplorerPage { topology, scenarios, instance, observation, readiness, summary };
enum class ExplorerReadiness { empty, not_run, blocked, optional_gap, ready };

inline constexpr int explorer_page_rows = 3;
inline constexpr int explorer_toolbar_rows = 2;
inline constexpr std::array<std::string_view, 5> availability_labels{"Unknown", "Present", "Missing", "Unreachable", "Local mock"};
inline constexpr std::array<std::string_view, 5> explorer_scenarios{
    "All present", "Optional missing", "Required missing", "Hub unavailable", "Custom observations"};

struct ExplorerNode {
    std::string_view id;
    int parent = -1;
    int depth = 0;
    ExplorerPlan plan = ExplorerPlan::unassigned;
    Availability observation = Availability::unknown;
    Availability effective = Availability::unknown;
    bool allows_local_mock = false;
    bool known = false, required = false, hub = false, path_supported = false;
};

struct ExplorerCounts {
    int total = 0, available = 0, required_unavailable = 0, optional_unavailable = 0;
    int unknown_observations = 0, topology_warnings = 0;
};

// Owns no saved data or transport. IDs borrow the immutable inventory record;
// SessionView releases the Explorer before reloading that inventory.
class SessionExplorer {
public:
    explicit SessionExplorer(const LabSession& setup);
    bool handle(Key key, ExplorerTime now);
    bool back(ExplorerTime now); // False at topology, so SessionView can close it.
    bool tick(ExplorerTime now);
    std::optional<ExplorerTime> wakeup() const { return due_; }
    bool pulse_bright() const { return bright_; }

    ExplorerPage page() const { return page_; }
    int focus() const { return focus_; }
    int scenario_focus() const { return scenario_focus_; }
    Availability observation_draft() const { return observation_draft_; }
    std::optional<ExplorerScenario> scenario() const { return scenario_; }
    bool scenario_applies(ExplorerScenario scenario) const;
    bool apply_scenario(ExplorerScenario scenario);
    bool observe(std::string_view id, Availability observation);
    bool scenario_rejected() const { return scenario_rejected_; }
    int size() const { return size_; }
    int page_index() const { return std::max(0, focus_ - explorer_toolbar_rows) / explorer_page_rows; }
    int page_count() const { return (size_ + explorer_page_rows - 1) / explorer_page_rows; }
    int ordered_index(int i) const { return order_[i]; }
    int inspected() const { return order_[focus_ - explorer_toolbar_rows]; }
    const ExplorerNode& node(int saved_index) const { return nodes_[saved_index]; }
    const ExplorerCounts& counts() const { return counts_; }
    ExplorerReadiness readiness() const;
    bool can_start() const
    {
        // Only Continue / Continue anyway acknowledges the current observations.
        return page_ == ExplorerPage::summary && scenario_ && counts_.available > 0 &&
               counts_.required_unavailable == 0;
    }

private:
    int scenario_target(ExplorerScenario scenario) const;
    void append_subtree(int index, int depth, int& next);
    void evaluate();
    void update_pulse(ExplorerTime now);

    std::array<ExplorerNode, session_instance_limit> nodes_{};
    std::array<int, session_instance_limit> order_{};
    std::array<bool, session_instance_limit> visited_{};
    int size_ = 0, focus_ = 0, scenario_focus_ = 0;
    ExplorerPage page_ = ExplorerPage::topology;
    std::optional<ExplorerScenario> scenario_;
    Availability observation_draft_ = Availability::unknown;
    ExplorerCounts counts_;
    std::optional<ExplorerTime> due_;
    bool bright_ = true, scenario_rejected_ = false;
};

} // namespace zml

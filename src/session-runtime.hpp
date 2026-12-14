#pragma once

#include "envii.hpp"
#include "session-explorer.hpp"
#include "unit-mock.hpp"

namespace zml {

struct EnvMockView {
    explicit EnvMockView(MockEnvTransport::Scenario scenario = MockEnvTransport::Scenario::normal)
        : transport(scenario) {}
    bool handle(Key key, EnvTime now);

    MockEnvTransport transport;
    EnvSession session{transport};
    EnvMetric metric = EnvMetric::temperature;
};

enum class RuntimePage { workspace, module, stop };

struct RuntimeInstance {
    int saved_index = 0;
    ExplorerNode node;
    std::variant<std::monostate, EnvMockView, UnitMock> model;

    const EnvMockView* env() const { return std::get_if<EnvMockView>(&model); }
    const UnitMock* unit() const { return std::get_if<UnitMock>(&model); }
    std::optional<EnvTime> wakeup(bool visible) const;
    std::string_view status() const;
};

class SessionRuntime {
public:
    // SessionView freezes the loaded inventory until the run is destroyed.
    SessionRuntime(const LabSession& setup, const SessionExplorer& explorer);
    bool handle(Key key, EnvTime now);
    bool tick(EnvTime now);
    std::optional<EnvTime> wakeup() const;

    RuntimePage page() const { return page_; }
    bool confirm_stop() const { return page_ == RuntimePage::stop && stop_; }
    int focus() const { return focus_; }
    int size() const { return counts_.total; }
    int available() const { return counts_.available; }
    int first() const { return focus_ / explorer_page_rows * explorer_page_rows; }
    const RuntimeInstance& row(int index) const { return rows_[index]; }

private:
    // Construct in place once per stable instance ID. EnvSession borrows its
    // sibling transport, so these rows must never be reordered or relocated.
    std::array<RuntimeInstance, session_instance_limit> rows_{};
    ExplorerCounts counts_;
    RuntimePage page_ = RuntimePage::workspace;
    int focus_ = 0;
    bool stop_ = false;
};

} // namespace zml

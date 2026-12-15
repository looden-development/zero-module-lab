#include "app.hpp"

#include <cassert>
#include <utility>

namespace zml {

SessionRuntime::SessionRuntime(const LabSession& setup, const SessionExplorer& explorer)
    : counts_(explorer.counts())
{
    for (int i = 0; i < size(); ++i) {
        auto& row = rows_[i];
        row.saved_index = explorer.ordered_index(i);
        row.node = explorer.node(row.saved_index);
        if (row.node.effective != Availability::present) continue;
        const auto& item = setup.instances[row.saved_index];
        assert(item.id == row.node.id);
        const auto type = catalog_entry(item.type_id)->type;
        if (type == ModuleType::envii) {
            auto& env = row.model.emplace<EnvMockView>();
            env.session.select(EnvRoute::mock);
            env.metric = instance_graph(item).value_or(EnvMetric::temperature);
        } else {
            row.model.emplace<UnitMock>(type, instance_unit_setting(item));
        }
    }
}

std::string_view RuntimeInstance::status() const
{
    if (!node.known) return "Unknown type";
    if (node.effective != Availability::present) {
        if (!node.path_supported) return "No valid path";
        return availability_labels[static_cast<unsigned>(node.effective)];
    }
    if (const auto* view = env()) {
        switch (view->session.state()) {
        case EnvState::running: return "Sampling";
        case EnvState::paused: return "Paused";
        case EnvState::failed: return "Error";
        default: return "Ready";
        }
    }
    const auto& state = unit()->state();
    if (const auto* flash = std::get_if<FlashLightMock>(&state)) {
        constexpr std::array labels{"Off", "Torch", "Flash", "Reduced"};
        return labels[static_cast<unsigned>(flash->light())];
    }
    if (const auto* radio = std::get_if<LoraMock>(&state)) {
        constexpr std::array labels{"Ready", "TX pending", "RX pending", "TX done", "RX done", "Timeout", "RX error"};
        return labels[static_cast<unsigned>(radio->radio())];
    }
    if (unit()->wakeup()) return "Held";
    return "Ready";
}

std::optional<EnvTime> RuntimeInstance::wakeup(bool visible) const
{
    if (env()) return env()->session.wakeup();
    if (!unit()) return {};
    // Held duration is derived from the press timestamp on return. Only
    // the open Dual Button screen needs the periodic display refresh.
    if (!visible && std::holds_alternative<DualButtonMock>(unit()->state())) return {};
    return unit()->wakeup();
}

std::optional<EnvTime> SessionRuntime::wakeup() const
{
    std::optional<EnvTime> earliest;
    for (int i = 0; i < size(); ++i) {
        auto due = rows_[i].wakeup(page_ == RuntimePage::module && i == focus_);
        if (due && (!earliest || *due < *earliest)) earliest = due;
    }
    return earliest;
}

bool SessionRuntime::tick(EnvTime now)
{
    bool redraw = false;
    for (int i = 0; i < size(); ++i) {
        auto& row = rows_[i];
        const bool visible = page_ == RuntimePage::module && i == focus_;
        const auto due = row.wakeup(visible);
        if (!due || *due > now) continue;
        const bool listed = page_ == RuntimePage::workspace && i >= first() && i < first() + explorer_page_rows;
        const auto previous = row.status();
        auto* env = std::get_if<EnvMockView>(&row.model);
        const bool changed = env ? env->session.advance(now) : std::get<UnitMock>(row.model).advance(now);
        redraw |= (visible && changed) || (listed && previous != row.status());
    }
    return redraw;
}

bool SessionRuntime::handle(Key key, EnvTime now)
{
    if (page_ == RuntimePage::stop) {
        if (key == Key::up || key == Key::down) {
            const bool next = key == Key::down;
            return std::exchange(stop_, next) != next;
        }
        if (key != Key::back && key != Key::enter) return false;
        page_ = RuntimePage::workspace;
        return true;
    }
    if (page_ == RuntimePage::module) {
        if (key == Key::back) {
            page_ = RuntimePage::workspace;
            return true;
        }
        auto& model = rows_[focus_].model;
        if (auto* env = std::get_if<EnvMockView>(&model)) return env->handle(key, now);
        return std::get<UnitMock>(model).handle(key, now);
    }
    // Stop occupies the toolbar above the first row.
    if (key == Key::back || (key == Key::enter && focus_ == -1)) {
        page_ = RuntimePage::stop;
        stop_ = false;
        return true;
    }
    if (key == Key::enter) {
        if (rows_[focus_].node.effective != Availability::present) return false;
        page_ = RuntimePage::module;
        tick(now);
        return true;
    }
    int next = focus_;
    if (key == Key::up) --next;
    if (key == Key::down) ++next;
    if (key == Key::left && first() > 0) next = first() - explorer_page_rows;
    if (key == Key::right && first() + explorer_page_rows < size()) next = first() + explorer_page_rows;
    next = std::clamp(next, -1, size() - 1);
    return std::exchange(focus_, next) != next;
}

} // namespace zml

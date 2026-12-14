#include "app.hpp"

#include <algorithm>

namespace zml {
namespace {

constexpr std::string_view ext_plan_type = "m5stack.lora-1262";
constexpr std::array<std::string_view, 3> graph_payloads{"", "graph=humidity", "graph=pressure"};
constexpr std::array graph_metrics{EnvMetric::temperature, EnvMetric::humidity, EnvMetric::pressure};

bool grove_i2c(std::string_view type)
{
    // Documented Port A interfaces only. A matching connector is not enough.
    constexpr std::array<std::string_view, 7> port_a{
        "m5stack.env-ii", "m5stack.joystick2", "m5stack.scroll", "m5stack.step16",
        "m5stack.bytebutton", session_hub_type, "m5stack.ext-io2",
    };
    return std::find(port_a.begin(), port_a.end(), type) != port_a.end();
}

bool usable_parent(const LabSession& setup, const LabInstance& child, const LabInstance& parent)
{
    if (!grove_i2c(child.type_id) || parent.type_id != session_hub_type) return false;
    auto* ancestor = &parent;
    for (std::size_t depth = 0; ancestor && depth < setup.instances.size(); ++depth) {
        if (ancestor->id == child.id) return false;
        if (ancestor->route.kind != RouteKind::parent) return true;
        ancestor = find_instance(setup, ancestor->route.parent_id);
    }
    return false;
}

int advance(int index, int direction, int size)
{
    return (index + direction + size) % size;
}

} // namespace

const LabInstance* find_instance(const LabSession& setup, std::string_view id)
{
    const auto item = std::find_if(setup.instances.begin(), setup.instances.end(),
                                   [id](const auto& entry) { return entry.id == id; });
    return item != setup.instances.end() ? &*item : nullptr;
}

std::optional<EnvMetric> instance_graph(const LabInstance& instance)
{
    if (instance.type_id != "m5stack.env-ii" || instance.configuration.version != 1) return std::nullopt;
    const auto match = std::find(graph_payloads.begin(), graph_payloads.end(), instance.configuration.data);
    if (match == graph_payloads.end()) return std::nullopt;
    return graph_metrics[match - graph_payloads.begin()];
}

bool supports_led_plan(std::string_view type_id)
{
    const auto* module = catalog_entry(type_id);
    if (!module) return false;
    switch (module->type) {
    case ModuleType::joystick2:
    case ModuleType::scroll:
    case ModuleType::step16:
    case ModuleType::bytebutton:
    case ModuleType::rgb: return true;
    default: return false;
    }
}

std::optional<int> instance_led_preset(const LabInstance& instance)
{
    if (!supports_led_plan(instance.type_id) || instance.configuration.version != 1) return {};
    const std::string_view payload = instance.configuration.data;
    if (payload.empty()) return 0;
    constexpr std::string_view prefix = "led=";
    if (payload.substr(0, prefix.size()) != prefix) return {};
    const auto match = std::find_if(unit_presets.begin(), unit_presets.end(), [&](const auto& preset) {
        return preset.token == payload.substr(prefix.size());
    });
    return match == unit_presets.end() ? std::nullopt :
           std::optional<int>(static_cast<int>(match - unit_presets.begin()));
}

void SessionView::start_setup()
{
    draft_ = *selected();
    setup_row_ = setup_first_ = 0;
    result_ = SessionResult::ok;
    page_ = SessionPage::setup;
}

void SessionView::close_setup()
{
    reload(draft_->id);
    draft_.reset();
    published_ = false;
    result_ = SessionResult::ok;
    page_ = selected() ? SessionPage::details : SessionPage::list;
    action_ = selected() ? static_cast<int>(SessionAction::setup) : 0;
}

bool SessionView::back_setup()
{
    switch (page_) {
    case SessionPage::setup:
        if (!published_ && setup_dirty()) {
            page_ = SessionPage::discard_setup_confirm;
            action_ = 0;
        } else {
            close_setup();
        }
        break;
    case SessionPage::remove_instance_confirm:
        page_ = SessionPage::instance_editor;
        action_ = static_cast<int>(InstanceField::remove);
        break;
    default:
        page_ = SessionPage::setup;
        break;
    }
    return true;
}

bool SessionView::commit_setup()
{
    result_ = published_ ? store_.sync() : store_.update(*selected(), *draft_);
    published_ = result_ == SessionResult::uncertain;
    if (result_ == SessionResult::ok || result_ == SessionResult::unchanged) close_setup();
    return true;
}

void SessionView::select_setup_row(int next)
{
    const int size = static_cast<int>(draft_->instances.size());
    setup_row_ = std::clamp(next, 0, size + 1);
    setup_first_ = std::clamp(setup_first_, std::max(0, setup_row_ - setup_rows + 1),
                              std::min(setup_row_, std::max(0, size + 2 - setup_rows)));
}

void SessionView::add_instance()
{
    auto id = new_session_id();
    if (id.empty() || id == draft_->id || find_instance(*draft_, id)) {
        result_ = SessionResult::failed;
    } else {
        draft_->instances.push_back({std::move(id), std::string(modules[picker_row_].id), {}, true, {}});
        select_setup_row(static_cast<int>(draft_->instances.size()));
        result_ = SessionResult::ok;
    }
    page_ = SessionPage::setup;
}

int SessionView::dependent_count() const
{
    return static_cast<int>(std::count_if(draft_->instances.begin(), draft_->instances.end(),
        [&](const auto& child) { return child.route.parent_id == instance().id; }));
}

void SessionView::remove_instance()
{
    for (auto& child : draft_->instances) {
        if (child.route.parent_id == instance().id) child.route = {};
    }
    draft_->instances.erase(draft_->instances.begin() + setup_row_ - 1);
    select_setup_row(std::min(setup_row_, static_cast<int>(draft_->instances.size())));
    result_ = SessionResult::ok;
    page_ = SessionPage::setup;
}

bool SessionView::editable_channel() const
{
    const auto& child = instance();
    const auto* parent = find_instance(*draft_, child.route.parent_id);
    return child.route.kind == RouteKind::parent && parent && usable_parent(*draft_, child, *parent);
}

bool supported_session_route(const LabSession& setup, const LabInstance& item)
{
    switch (item.route.kind) {
    case RouteKind::unspecified: return true;
    case RouteKind::grove: return grove_i2c(item.type_id);
    case RouteKind::ext: return item.type_id == ext_plan_type;
    case RouteKind::parent: {
        const auto* parent = find_instance(setup, item.route.parent_id);
        return parent && usable_parent(setup, item, *parent) && item.route.channel &&
               *item.route.channel < pahub_channels;
    }
    }
    return false;
}

bool SessionView::supported_plan() const { return supported_session_route(*draft_, instance()); }

bool SessionView::change_instance(InstanceField field, int direction)
{
    auto& item = draft_->instances[setup_row_ - 1];
    switch (field) {
    case InstanceField::role:
        item.required = !item.required;
        break;
    case InstanceField::route: {
        std::vector<PlannedRoute> choices(1); // Unassigned is always available.
        if (grove_i2c(item.type_id)) {
            choices.push_back({RouteKind::grove, {}, {}});
            for (const auto& parent : draft_->instances) {
                if (usable_parent(*draft_, item, parent)) {
                    choices.push_back({RouteKind::parent, parent.id, 0});
                }
            }
        } else if (item.type_id == ext_plan_type) {
            choices.push_back({RouteKind::ext, {}, {}});
        }
        const auto current = std::find_if(choices.begin(), choices.end(), [&](const auto& route) {
            return route.kind == item.route.kind && route.parent_id == item.route.parent_id;
        });
        if (current != choices.end() && choices.size() == 1) return false;
        // Preserve legacy plans until the owner actually changes the route.
        const int next = current == choices.end() ? 0 :
            advance(static_cast<int>(current - choices.begin()), direction, static_cast<int>(choices.size()));
        item.route = std::move(choices[next]);
        break;
    }
    case InstanceField::channel: {
        if (!editable_channel()) return false;
        const auto channel = item.route.channel.value_or(pahub_channels);
        item.route.channel = channel < pahub_channels ?
            static_cast<unsigned>(advance(static_cast<int>(channel), direction, pahub_channels)) :
            (direction > 0 ? 0 : pahub_channels - 1);
        break;
    }
    case InstanceField::setting: {
        const auto graph = instance_graph(item);
        if (graph) {
            const auto current = std::find(graph_metrics.begin(), graph_metrics.end(), *graph);
            item.configuration.data = graph_payloads[advance(static_cast<int>(current - graph_metrics.begin()),
                                                              direction, static_cast<int>(graph_metrics.size()))];
        } else if (const auto preset = instance_led_preset(item)) {
            const auto next = advance(*preset, direction, unit_presets.size());
            item.configuration.data = next == 0 ? std::string{} : "led=" + std::string(unit_presets[next].token);
        } else if (!change_expansion_plan(item, direction)) return false;
        break;
    }
    case InstanceField::remove:
        return false;
    }
    result_ = SessionResult::ok;
    return true;
}

bool SessionView::handle_setup(Key key)
{
    const int vertical = key == Key::up ? -1 : key == Key::down ? 1 : 0;
    const int horizontal = key == Key::left ? -1 : key == Key::right ? 1 : 0;
    if (published_) return key == Key::enter && commit_setup();
    if (page_ == SessionPage::setup) {
        const int size = static_cast<int>(draft_->instances.size());
        if (vertical) {
            const int previous = setup_row_;
            select_setup_row(previous + vertical);
            return setup_row_ != previous;
        }
        if (key != Key::enter) return false;
        if (setup_row_ == 0) {
            if (draft_->instances.size() == session_instance_limit) return false;
            picker_row_ = picker_first_ = 0;
            page_ = SessionPage::module_picker;
        } else if (setup_row_ > size) {
            return commit_setup();
        } else {
            page_ = SessionPage::instance_editor;
            action_ = 0;
        }
        return true;
    }
    if (page_ == SessionPage::module_picker) {
        if (key == Key::enter) {
            add_instance();
            return true;
        }
        const int next = std::clamp(picker_row_ + vertical, 0, static_cast<int>(modules.size()) - 1);
        picker_first_ = std::clamp(picker_first_, std::max(0, next - catalog_rows + 1), next);
        return std::exchange(picker_row_, next) != next;
    }
    if (page_ == SessionPage::instance_editor) {
        const auto field = static_cast<InstanceField>(action_);
        if (horizontal) return change_instance(field, horizontal);
        if (key == Key::enter && field == InstanceField::remove) {
            page_ = SessionPage::remove_instance_confirm;
            action_ = 0;
            return true;
        }
        const int next = std::clamp(action_ + vertical, 0, static_cast<int>(InstanceField::remove));
        return std::exchange(action_, next) != next;
    }
    if (key == Key::enter) {
        if (action_ == 0) return back_setup();
        if (page_ == SessionPage::remove_instance_confirm) remove_instance();
        else close_setup();
        return true;
    }
    const int next = std::clamp(action_ + vertical, 0, 1);
    return std::exchange(action_, next) != next;
}

} // namespace zml

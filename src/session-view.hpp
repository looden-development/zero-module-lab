#pragma once

#include "lab-sessions.hpp"

#include <utility>

namespace zml {

enum class Key;
enum class EnvMetric;
enum class SessionPage {
    list, details, editor, delete_confirm, setup, module_picker,
    instance_editor, remove_instance_confirm, discard_setup_confirm
};
enum class SessionEdit { create, rename, duplicate };
enum class InstanceField { role, route, channel, setting, remove };
inline constexpr int setup_rows = 4;

std::optional<EnvMetric> instance_graph(const LabInstance& instance);
bool supports_led_plan(std::string_view type_id);
std::optional<int> instance_led_preset(const LabInstance& instance);

struct ExpansionPlan { std::string_view label; std::string value; };
bool supports_expansion_plan(std::string_view type_id);
std::optional<ExpansionPlan> instance_expansion_plan(const LabInstance& instance);
bool change_expansion_plan(LabInstance& instance, int direction);

class SessionView {
public:
    explicit SessionView(std::filesystem::path path) : store_(std::move(path)) {}

    void open();
    // False means Esc on the list should return to Home.
    bool back();
    bool handle(Key key);
    bool text(std::string_view input);

    SessionPage page() const { return page_; }
    SessionEdit edit() const { return edit_; }
    const SessionInventory& inventory() const { return inventory_; }
    const LabSession* selected() const;
    int row() const { return row_; }
    int first() const { return first_; }
    int action() const { return action_; }
    const std::string& name() const { return name_; }
    SessionResult result() const { return result_; }
    bool published() const { return published_; }
    std::string_view notice() const;
    const LabSession& setup() const { return *draft_; }
    bool setup_dirty() const { return draft_->instances != selected()->instances; }
    int setup_row() const { return setup_row_; }
    int setup_first() const { return setup_first_; }
    int picker_row() const { return picker_row_; }
    int picker_first() const { return picker_first_; }
    const LabInstance& instance() const { return draft_->instances[setup_row_ - 1]; }
    bool editable_channel() const;
    bool supported_plan() const;
    int dependent_count() const;

private:
    void reload(std::string_view id = {});
    void start_edit(SessionEdit edit);
    bool commit_edit();
    bool commit_delete();
    void start_setup();
    void close_setup();
    bool back_setup();
    bool handle_setup(Key key);
    bool commit_setup();
    void select_setup_row(int next);
    void add_instance();
    void remove_instance();
    bool change_instance(InstanceField field, int direction);

    SessionStore store_;
    SessionInventory inventory_;
    SessionPage page_ = SessionPage::list;
    SessionEdit edit_ = SessionEdit::create;
    SessionResult result_ = SessionResult::ok;
    std::string name_;
    std::optional<LabSession> draft_;
    int row_ = 0;
    int first_ = 0;
    int action_ = 0;
    int setup_row_ = 0;
    int setup_first_ = 0;
    int picker_row_ = 0;
    int picker_first_ = 0;
    bool published_ = false;
};

} // namespace zml

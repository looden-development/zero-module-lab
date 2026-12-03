#pragma once

#include "lab-sessions.hpp"

#include <utility>

namespace zml {

enum class Key;
enum class SessionPage { list, details, editor, delete_confirm };
enum class SessionEdit { create, rename, duplicate };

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

private:
    void reload(std::string_view id = {});
    void start_edit(SessionEdit edit);
    bool commit_edit();
    bool commit_delete();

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
    bool published_ = false;
};

} // namespace zml

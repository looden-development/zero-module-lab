#include "app.hpp"

#include <algorithm>
#include <utility>

namespace zml {

const LabSession* SessionView::selected() const
{
    return row_ > 0 && row_ <= static_cast<int>(inventory_.records.size()) ?
           &inventory_.records[row_ - 1] : nullptr;
}

void SessionView::reload(std::string_view id)
{
    inventory_ = store_.load();
    row_ = 0;
    for (const auto& record : inventory_.records) {
        if (record.id == id) {
            row_ = 1 + static_cast<int>(&record - inventory_.records.data());
            break;
        }
    }
    first_ = std::max(0, row_ - 4);
}

void SessionView::open()
{
    page_ = SessionPage::list;
    result_ = SessionResult::ok;
    reload();
}

bool SessionView::back()
{
    if (page_ == SessionPage::list) return false;
    if (page_ >= SessionPage::setup) return back_setup();
    if (published_) {
        // The atomic operation already happened. Reopen what is presently on disk.
        open();
    } else {
        const auto* record = selected();
        if (result_ == SessionResult::conflict) {
            reload(record ? record->id : std::string{});
        }
        page_ = page_ == SessionPage::details || !selected() ? SessionPage::list : SessionPage::details;
    }
    draft_.reset();
    published_ = false;
    result_ = SessionResult::ok;
    action_ = 0;
    return true;
}

void SessionView::start_edit(SessionEdit edit)
{
    edit_ = edit;
    page_ = SessionPage::editor;
    result_ = SessionResult::ok;
    if (edit == SessionEdit::create) {
        draft_ = LabSession{new_session_id(), {}, {}};
        name_.clear();
    } else if (edit == SessionEdit::rename) {
        draft_ = *selected();
        name_ = draft_->name;
    } else {
        draft_ = copy_session(*selected());
        constexpr std::string_view suffix = " copy";
        name_ = selected()->name.substr(0, session_name_limit - suffix.size());
        while (!name_.empty() && name_.back() == ' ') name_.pop_back();
        name_ += suffix;
    }
}

bool SessionView::text(std::string_view input)
{
    if (page_ != SessionPage::editor || published_) return false;
    const auto previous = name_.size();
    for (char ch : input) {
        if (!session_name_char(ch)) continue;
        if (name_.size() == session_name_limit) break;
        name_.push_back(ch);
    }
    if (name_.size() == previous) return false;
    result_ = SessionResult::ok;
    return true;
}

bool SessionView::commit_edit()
{
    if (published_) {
        result_ = store_.sync();
    } else if (!valid_session_name(name_)) {
        result_ = SessionResult::invalid;
    } else {
        if (edit_ == SessionEdit::create && (!draft_ || draft_->id.empty())) {
            draft_ = LabSession{new_session_id(), {}, {}};
        } else if (edit_ == SessionEdit::duplicate && !draft_) {
            draft_ = copy_session(*selected());
        }
        if (!draft_ || draft_->id.empty()) {
            result_ = SessionResult::failed;
        } else if (edit_ == SessionEdit::rename) {
            result_ = store_.rename(*selected(), name_);
        } else {
            draft_->name = name_;
            result_ = store_.create(*draft_);
        }
    }
    published_ = result_ == SessionResult::uncertain;
    if (result_ == SessionResult::ok || result_ == SessionResult::unchanged) {
        reload(draft_->id);
        draft_.reset();
        page_ = selected() ? SessionPage::details : SessionPage::list;
        action_ = 0;
    }
    return true;
}

bool SessionView::commit_delete()
{
    result_ = published_ ? store_.sync() : store_.remove(*selected());
    published_ = result_ == SessionResult::uncertain;
    if (result_ == SessionResult::ok) open();
    return true;
}

bool SessionView::handle(Key key)
{
    if (page_ >= SessionPage::setup) return handle_setup(key);
    if (page_ == SessionPage::editor) {
        if (key == Key::enter) return commit_edit();
        if (!published_ && key == Key::backspace && !name_.empty()) {
            name_.pop_back();
            result_ = SessionResult::ok;
            return true;
        }
        return false;
    }
    if (key == Key::enter) {
        if (page_ == SessionPage::list) {
            if (selected()) {
                page_ = SessionPage::details;
                action_ = 0;
            } else {
                start_edit(SessionEdit::create);
            }
        } else if (page_ == SessionPage::details) {
            if (action_ == 3) {
                start_setup();
            } else if (action_ == 2) {
                page_ = SessionPage::delete_confirm;
                action_ = 0;
            } else {
                start_edit(action_ == 0 ? SessionEdit::rename : SessionEdit::duplicate);
            }
        } else if (published_ || action_ == 1) {
            return commit_delete();
        } else {
            return back();
        }
        return true;
    }
    const int direction = key == Key::up ? -1 : key == Key::down ? 1 : 0;
    if (direction == 0 || published_) return false;
    if (page_ != SessionPage::list) {
        const int next = std::clamp(action_ + direction, 0, page_ == SessionPage::details ? 3 : 1);
        return std::exchange(action_, next) != next;
    }
    const int next = std::clamp(row_ + direction, 0, static_cast<int>(inventory_.records.size()));
    first_ = std::clamp(first_, next - 4, next);
    return std::exchange(row_, next) != next;
}

std::string_view SessionView::notice() const
{
    switch (result_) {
    case SessionResult::invalid: return page_ >= SessionPage::setup ?
                                        "Invalid setup. Edit kept." : "Invalid name. Check spaces and length.";
    case SessionResult::name_taken: return "A saved session already uses this name.";
    case SessionResult::limit: return "Session storage limit or partial list.";
    case SessionResult::unavailable: return "Session storage unavailable or busy.";
    case SessionResult::conflict: return page_ >= SessionPage::setup ?
                                         "Record changed. Discard to reload." : "Record changed. Esc to reload.";
    case SessionResult::failed: return page_ == SessionPage::delete_confirm ? "Delete failed. Record kept." :
                                       page_ >= SessionPage::setup ? "Operation failed. Edits kept." :
                                       "Save failed. Edit kept.";
    case SessionResult::uncertain: return "Change applied. Sync unconfirmed.";
    default: return {};
    }
}

} // namespace zml

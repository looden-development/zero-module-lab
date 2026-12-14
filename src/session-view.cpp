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
    runtime_.reset();
    explorer_.reset();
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

bool SessionView::back(ExplorerTime now)
{
    if (runtime_) return runtime_->handle(Key::back, now);
    if (page_ == SessionPage::list) return false;
    if (explorer_) {
        if (!explorer_->back(now)) {
            explorer_.reset();
            page_ = SessionPage::details;
            action_ = static_cast<int>(SessionAction::open);
        }
        return true;
    }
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

void SessionView::start_explorer()
{
    const auto id = selected()->id;
    reload(id);
    if (const auto* record = selected()) {
        result_ = SessionResult::ok;
        explorer_ = std::make_unique<SessionExplorer>(*record);
        page_ = SessionPage::explorer;
    } else {
        result_ = SessionResult::unavailable;
        page_ = SessionPage::list;
    }
}

bool SessionView::handle(Key key, ExplorerTime now)
{
    if (runtime_) {
        if (key == Key::enter && runtime_->confirm_stop()) {
            runtime_.reset();
            explorer_->back(now); // Summary to readiness
            explorer_->back(now); // Restore topology and its visible pulse, if any
            return true;
        }
        return runtime_->handle(key, now);
    }
    if (explorer_) {
        if (key == Key::enter && explorer_->can_start()) {
            runtime_ = std::make_unique<SessionRuntime>(*selected(), *explorer_);
            return true;
        }
        return explorer_->handle(key, now);
    }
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
            switch (static_cast<SessionAction>(action_)) {
            case SessionAction::open: start_explorer(); break;
            case SessionAction::setup: start_setup(); break;
            case SessionAction::rename: start_edit(SessionEdit::rename); break;
            case SessionAction::duplicate: start_edit(SessionEdit::duplicate); break;
            case SessionAction::remove:
                page_ = SessionPage::delete_confirm;
                action_ = 0;
                break;
            }
        } else if (published_ || action_ == 1) {
            return commit_delete();
        } else {
            return back(now);
        }
        return true;
    }
    const int direction = key == Key::up ? -1 : key == Key::down ? 1 : 0;
    if (direction == 0 || published_) return false;
    if (page_ != SessionPage::list) {
        const int next = std::clamp(action_ + direction, 0, page_ == SessionPage::details ? static_cast<int>(session_actions.size()) - 1 : 1);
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

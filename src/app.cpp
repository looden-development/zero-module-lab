#include "app.hpp"

#include <algorithm>
#include <utility>

namespace zml {
namespace {

constexpr std::array home_screens{Screen::catalog, Screen::diagnostics, Screen::settings,
                                  Screen::about, Screen::exit};

int step(Key key, Key previous, Key next)
{
    if (key == previous) {
        return -1;
    }
    return key == next ? 1 : 0;
}

} // namespace

App::App(std::filesystem::path config)
    : config_(std::move(config)), saved_(load_preferences(config_)), preview_(saved_)
{
}

bool App::handle_home(Key key)
{
    if (key >= Key::one && key <= Key::five) {
        home_ = static_cast<int>(key) - static_cast<int>(Key::one);
    } else if (key != Key::enter) {
        const int next = std::clamp(home_ + step(key, Key::up, Key::down), 0,
                                    static_cast<int>(home_screens.size()) - 1);
        return std::exchange(home_, next) != next;
    }

    screen_ = home_screens[home_];
    if (screen_ == Screen::settings) {
        preview_ = saved_;
        setting_ = 0;
        save_status_ = SaveStatus::none;
    }
    return true;
}

bool App::handle_catalog(Key key)
{
    if (key == Key::enter) {
        screen_ = Screen::details;
        return true;
    }

    const int next = std::clamp(module_ + step(key, Key::up, Key::down), 0,
                                static_cast<int>(modules.size()) - 1);
    if (std::exchange(module_, next) == next) {
        return false;
    }
    first_module_ = std::clamp(first_module_, module_ - catalog_rows + 1, module_);
    return true;
}

bool App::handle_settings(Key key)
{
    if (key == Key::enter) {
        if (preview_ == saved_) {
            save_status_ = SaveStatus::unchanged;
        } else if (save_preferences(config_, preview_)) {
            saved_ = preview_;
            save_status_ = SaveStatus::saved;
        } else {
            save_status_ = SaveStatus::failed;
        }
        return true;
    }
    const int direction = step(key, Key::left, Key::right);
    if (direction == 0) {
        const int next = std::clamp(setting_ + step(key, Key::up, Key::down), 0, 1);
        return std::exchange(setting_, next) != next;
    }

    if (setting_ == 0) {
        constexpr int count = static_cast<int>(skin_names.size());
        preview_.skin = static_cast<Skin>((static_cast<int>(preview_.skin) + direction + count) % count);
    } else {
        preview_.mode = preview_.mode == Mode::dark ? Mode::light : Mode::dark;
    }
    save_status_ = SaveStatus::none;
    return true;
}

bool App::dispatch(Key key)
{
    if (screen_ == Screen::exit) {
        return false;
    }
    if (screen_ == Screen::home) {
        return handle_home(key);
    }
    if (key == Key::back) {
        screen_ = screen_ == Screen::details ? Screen::catalog : Screen::home;
        return true;
    }
    if (screen_ == Screen::catalog) {
        return handle_catalog(key);
    }
    if (screen_ == Screen::settings) {
        return handle_settings(key);
    }
    return false;
}

} // namespace zml

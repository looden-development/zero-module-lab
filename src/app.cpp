#include "app.hpp"

#include <algorithm>
#include <utility>

namespace zml {
namespace {

int step(Key key, Key previous, Key next)
{
    if (key == previous) {
        return -1;
    }
    return key == next ? 1 : 0;
}

} // namespace

App::App(std::filesystem::path config, MockEnvTransport::Scenario mock, BusProvider fixture,
         std::filesystem::path sessions)
    : config_(std::move(config)), saved_(load_preferences(config_)), preview_(saved_), env_mock_(mock),
      bus_fixture_(fixture), sessions_(std::move(sessions))
{
}

App::App(std::filesystem::path config, std::filesystem::path sessions)
    : App(std::move(config), MockEnvTransport::Scenario::normal, fixture_bus_snapshot, std::move(sessions))
{
}

bool App::handle_home(Key key)
{
    if (key >= Key::one && key <= Key::six) {
        home_ = static_cast<int>(key) - static_cast<int>(Key::one);
    } else if (key != Key::enter) {
        const int next = std::clamp(home_ + step(key, Key::up, Key::down), 0,
                                    static_cast<int>(home_items.size()) - 1);
        return std::exchange(home_, next) != next;
    }

    screen_ = home_items[home_].screen;
    if (screen_ == Screen::settings) {
        preview_ = saved_;
        setting_ = 0;
        save_status_ = SaveStatus::none;
    } else if (screen_ == Screen::diagnostics) {
        diagnostics_.enter();
    } else if (screen_ == Screen::sessions) {
        sessions_.open();
    }
    return true;
}

bool App::handle_catalog(Key key)
{
    if (key == Key::enter) {
        env_route_choice_ = EnvRoute::mock;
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

bool App::handle_env_details(Key key)
{
    if (key == Key::enter) {
        env_mock_.reset();
        env_session_.select(env_route_choice_);
        env_metric_ = EnvMetric::temperature;
        screen_ = Screen::envii;
        return true;
    }
    if (key != Key::up && key != Key::down) {
        return false;
    }
    const auto route = key == Key::up ? EnvRoute::mock : EnvRoute::grove;
    return std::exchange(env_route_choice_, route) != route;
}

bool App::handle_env(Key key, EnvTime now)
{
    if (env_session_.route() != EnvRoute::mock) {
        return false;
    }
    if (key == Key::enter) {
        if (env_session_.state() == EnvState::failed) {
            env_mock_.reset();
        }
        return env_session_.toggle(now);
    }
    const int direction = step(key, Key::left, Key::right);
    if (direction == 0) {
        return false;
    }
    env_metric_ = static_cast<EnvMetric>((static_cast<int>(env_metric_) + direction + 3) % 3);
    return true;
}

bool App::tick(EnvTime now)
{
    if (unit_mock_) return unit_mock_->advance(now);
    if (screen_ == Screen::sessions) return sessions_.tick_explorer(now);
    return screen_ == Screen::envii && env_session_.advance(now);
}

int App::wait_ms(EnvTime now) const
{
    const auto next = unit_mock_ ? unit_mock_->wakeup() :
                      screen_ == Screen::envii ? env_session_.wakeup() :
                      screen_ == Screen::sessions ? sessions_.explorer_wakeup() : std::nullopt;
    if (!next) {
        return -1;
    }
    return *next <= now ? 0 : static_cast<int>(std::chrono::ceil<std::chrono::milliseconds>(*next - now).count());
}

bool App::dispatch(Key key, EnvTime now)
{
    if (key == Key::backspace && !wants_text()) key = Key::back;
    if (screen_ == Screen::exit) {
        return false;
    }
    if (screen_ == Screen::home) {
        return handle_home(key);
    }
    if (screen_ == Screen::sessions) {
        if (key == Key::back) {
            if (!sessions_.back(now)) screen_ = Screen::home;
            return true;
        }
        return sessions_.handle(key, now);
    }
    if (screen_ == Screen::diagnostics) {
        if (key == Key::back) {
            if (!diagnostics_.back()) screen_ = Screen::home;
            return true;
        }
        if (key == Key::enter) return diagnostics_.open();
        if (key == Key::left && diagnostics_.request_refresh()) {
            if (diagnostics_.mock()) {
                diagnostics_.take_request();
                diagnostics_.complete(bus_fixture_());
            }
            return true;
        }
        return diagnostics_.move(step(key, Key::up, Key::down));
    }
    if (key == Key::back) {
        if (screen_ == Screen::envii) {
            env_session_.stop();
            screen_ = Screen::details;
        } else if (screen_ == Screen::unit_mock) {
            unit_mock_.reset();
            screen_ = Screen::details;
        } else {
            screen_ = screen_ == Screen::details ? Screen::catalog : Screen::home;
        }
        return true;
    }
    if (screen_ == Screen::catalog) {
        return handle_catalog(key);
    }
    if (screen_ == Screen::settings) {
        return handle_settings(key);
    }
    if (screen_ == Screen::details && modules[module_].type == ModuleType::envii) {
        return handle_env_details(key);
    }
    if (screen_ == Screen::details && modules[module_].type != ModuleType::catalog_only && key == Key::enter) {
        unit_mock_.emplace(modules[module_].type);
        screen_ = Screen::unit_mock;
        return true;
    }
    if (screen_ == Screen::unit_mock) return unit_mock_->handle(key, now);
    if (screen_ == Screen::envii) {
        return handle_env(key, now);
    }
    return false;
}

bool App::complete_bus_request(BusSnapshot snapshot)
{
    diagnostics_.complete(std::move(snapshot));
    return screen_ == Screen::diagnostics;
}

} // namespace zml

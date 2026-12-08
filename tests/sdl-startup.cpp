#include "sdl-input.hpp"

#include <SDL.h>
#include <cstdio>

namespace {

bool press(SDL_Keycode key)
{
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = key;
    event.key.keysym.mod = KMOD_NONE;
    return SDL_PushEvent(&event) == 1;
}

bool navigate(SDL_Keycode up, SDL_Keycode down, SDL_Keycode left, SDL_Keycode right)
{
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    const SDL_Keycode keys[]{
        SDLK_1, down, down, down, down, down, down, up, SDLK_RETURN, SDLK_ESCAPE, SDLK_ESCAPE,
        down, down, down, SDLK_RETURN, left, right, right, down, right, up,
    };
    for (const auto key : keys) {
        if (!press(key)) {
            return false;
        }
    }
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    zml::App app({});
    return SDL_PushEvent(&quit) == 1 && zml::run_platform(app) == 0 &&
           app.module_index() == 5 && app.first_module() == 2 &&
           app.screen() == zml::Screen::settings && app.setting_index() == 0 &&
           app.appearance() == zml::Preferences{zml::Skin::industrial, zml::Mode::light};
}

constexpr SDL_Keycode home_digits[]{SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6};

bool direct_home()
{
    using zml::Screen;
    constexpr Screen expected[]{Screen::catalog, Screen::sessions, Screen::diagnostics,
                                Screen::settings, Screen::about, Screen::exit};
    for (std::size_t i = 0; i < std::size(home_digits); ++i) {
        zml::App app({});
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.sym = home_digits[i];
        if (!zml::handle_sdl_input(app, event) || app.screen() != expected[i] ||
            app.home_index() != static_cast<int>(i)) return false;
    }
    return true;
}

bool navigate_back()
{
    using zml::Screen;
    for (const auto key : {SDLK_ESCAPE, SDLK_BACKSPACE}) {
        zml::App app({});
        const auto send = [&](SDL_Keycode code, Uint8 repeat = 0) {
            SDL_Event event{};
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = code;
            event.key.repeat = repeat;
            return zml::handle_sdl_input(app, event);
        };
        if (!send(SDLK_1) || !send(SDLK_RETURN) || app.screen() != Screen::details ||
            !send(key) || app.screen() != Screen::catalog || send(key, 1) || send(key, 1) ||
            app.screen() != Screen::catalog || !send(key) || app.screen() != Screen::home) return false;
        for (std::size_t i = 1; i < zml::home_items.size(); ++i) {
            if (!send(SDLK_DOWN)) return false;
        }
        if (send(key) || send(key, 1) || app.screen() != Screen::home ||
            app.home_index() != static_cast<int>(zml::home_items.size() - 1)) return false;
    }
    return true;
}

bool edit_session()
{
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    zml::App app({});
    if (!press(SDLK_2) || !press(SDLK_RETURN) || !press(SDLK_x)) return false;
    for (const auto key : home_digits) {
        if (!press(key)) return false;
    }
    if (SDL_PushEvent(&quit) != 1 || zml::run_platform(app) != 0 ||
        app.screen() != zml::Screen::sessions || !app.wants_text() || !app.sessions().name().empty()) {
        return false;
    }

    // SDL2-compat cannot enqueue synthesized text using SDL_PushEvent.
    SDL_Event event{};
    event.type = SDL_TEXTINPUT;
    std::snprintf(event.text.text, sizeof event.text.text, "%s", "FxZc WASD 123456-_[!é");
    if (!zml::handle_sdl_input(app, event)) return false;
    event = {};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_BACKSPACE;
    if (!zml::handle_sdl_input(app, event) || !app.wants_text() ||
        app.sessions().name() != "FxZc WASD 123456-") return false;
    event.key.repeat = 1;
    if (!zml::handle_sdl_input(app, event) || !app.wants_text() ||
        app.sessions().name() != "FxZc WASD 123456") return false;
    event.key.repeat = 0;
    event.key.keysym.sym = SDLK_RETURN;
    return zml::handle_sdl_input(app, event) && app.wants_text() &&
           app.sessions().name() == "FxZc WASD 123456" &&
           app.sessions().result() == zml::SessionResult::unavailable;
}

Uint32 stop_demo(Uint32, void*)
{
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    SDL_PushEvent(&quit);
    return 0;
}

bool scheduled_demo()
{
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    if (!press(SDLK_1) || !press(SDLK_RETURN) || !press(SDLK_RETURN) || !press(SDLK_RETURN)) {
        return false;
    }
    const auto timer = SDL_AddTimer(350, stop_demo, nullptr);
    if (!timer) {
        return false;
    }
    zml::App app({});
    const int status = zml::run_platform(app);
    SDL_RemoveTimer(timer);
    return status == 0 && app.screen() == zml::Screen::envii &&
           app.env_session().history().size() == 1;
}

} // namespace

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL startup: %s\n", SDL_GetError());
        return 1;
    }

    const bool navigated = direct_home() && navigate_back() && navigate(SDLK_f, SDLK_x, SDLK_z, SDLK_c) &&
                           navigate(SDLK_w, SDLK_s, SDLK_a, SDLK_d) &&
                           navigate(SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT);
    const bool edited = edit_session();
    const bool sampled = scheduled_demo();
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    zml::App app({});
    const bool exited = press(SDLK_6) && zml::run_platform(app) == 0 &&
                        app.screen() == zml::Screen::exit;
    SDL_Quit();
    if (!navigated) {
        std::fputs("Simulator keyboard navigation failed.\n", stderr);
    }
    if (!exited) {
        std::fputs("Simulator did not exit via the Home shortcut.\n", stderr);
    }
    if (!sampled) {
        std::fputs("Simulator did not sample on its timed wakeup.\n", stderr);
    }
    if (!edited) {
        std::fputs("Simulator text input did not isolate navigation or preserve the draft.\n", stderr);
    }
    return navigated && exited && sampled && edited ? 0 : 1;
}

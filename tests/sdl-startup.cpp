#include "app.hpp"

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
        down, down, SDLK_RETURN, left, right, right, down, right, up,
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

    const bool navigated = navigate(SDLK_f, SDLK_x, SDLK_z, SDLK_c) &&
                           navigate(SDLK_w, SDLK_s, SDLK_a, SDLK_d) &&
                           navigate(SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT);
    const bool sampled = scheduled_demo();
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    zml::App app({});
    const bool exited = press(SDLK_5) && zml::run_platform(app) == 0 &&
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
    return navigated && exited && sampled ? 0 : 1;
}

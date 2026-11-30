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

} // namespace

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL startup: %s\n", SDL_GetError());
        return 1;
    }

    const bool navigated = navigate(SDLK_f, SDLK_x, SDLK_z, SDLK_c) &&
                           navigate(SDLK_w, SDLK_s, SDLK_a, SDLK_d) &&
                           navigate(SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT);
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
    return navigated && exited ? 0 : 1;
}

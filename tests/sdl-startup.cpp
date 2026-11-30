#include "app.hpp"

#include <SDL.h>
#include <cstdio>

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL startup: %s\n", SDL_GetError());
        return 1;
    }

    // Queue normal simulator events, then start with the same backend as a no-argument launch.
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_5;
    zml::App app({});
    const bool exited = SDL_PushEvent(&event) == 1 && zml::run_platform(app) == 0 &&
                        app.screen() == zml::Screen::exit;
    SDL_Quit();
    if (!exited) {
        std::fputs("Simulator did not exit via the Home shortcut.\n", stderr);
    }
    return exited ? 0 : 1;
}

#include "app.hpp"

#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <memory>

namespace zml {
namespace {

Key map_key(SDL_Keycode code)
{
    switch (code) {
    case SDLK_f: case SDLK_w: case SDLK_UP: return Key::up;
    case SDLK_x: case SDLK_s: case SDLK_DOWN: return Key::down;
    case SDLK_z: case SDLK_a: case SDLK_LEFT: return Key::left;
    case SDLK_c: case SDLK_d: case SDLK_RIGHT: return Key::right;
    case SDLK_RETURN: case SDLK_KP_ENTER: return Key::enter;
    case SDLK_ESCAPE: return Key::back;
    case SDLK_1: return Key::one;
    case SDLK_2: return Key::two;
    case SDLK_3: return Key::three;
    case SDLK_4: return Key::four;
    case SDLK_5: return Key::five;
    default: return Key::none;
    }
}

int sdl_error()
{
    std::fprintf(stderr, "SDL2: %s\n", SDL_GetError());
    return 1;
}

bool present(SDL_Window* window, SDL_Surface* source)
{
    auto* surface = SDL_GetWindowSurface(window);
    if (!surface) {
        return false;
    }
    const int scale = std::max(1, std::min(surface->w / width, surface->h / height));
    SDL_Rect destination{(surface->w - width * scale) / 2, (surface->h - height * scale) / 2,
                         width * scale, height * scale};
    return SDL_FillRect(surface, nullptr, SDL_MapRGB(surface->format, 0, 0, 0)) == 0 &&
           SDL_BlitScaled(source, nullptr, surface, &destination) == 0 &&
           SDL_UpdateWindowSurface(window) == 0;
}

} // namespace

int run_platform(App& app)
{
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        return sdl_error();
    }
    struct Video {
        ~Video() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    } video;

    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("Zero Module Lab", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                         width * 3, height * 3, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI),
        SDL_DestroyWindow);
    if (!window) {
        return sdl_error();
    }
    SDL_SetWindowMinimumSize(window.get(), width, height);
    Frame frame;
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> source(
        SDL_CreateRGBSurfaceWithFormatFrom(frame.data(), width, height, 32,
                                          width * sizeof(frame[0]), SDL_PIXELFORMAT_RGB888),
        SDL_FreeSurface);
    if (!source) {
        return sdl_error();
    }

    bool changed = true;
    bool redraw = true;
    while (app.screen() != Screen::exit) {
        if (changed) {
            render(app, frame);
        }
        if (redraw && !present(window.get(), source.get())) {
            return sdl_error();
        }
        SDL_Event event;
        const int timeout = app.wait_ms();
        SDL_ClearError();
        if (!SDL_WaitEventTimeout(&event, timeout)) {
            if (timeout < 0 || *SDL_GetError()) {
                return sdl_error();
            }
            redraw = changed = app.tick();
            continue;
        }
        if (event.type == SDL_QUIT) {
            return 0;
        }
        changed = false;
        if (event.type == SDL_KEYDOWN) {
            const Key key = map_key(event.key.keysym.sym);
            if (!event.key.repeat || (key >= Key::up && key <= Key::right)) {
                changed = app.dispatch(key);
            }
        }
        changed = app.tick() || changed;
        redraw = changed || (event.type == SDL_WINDOWEVENT &&
                 (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                  event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED));
    }
    return 0;
}

} // namespace zml

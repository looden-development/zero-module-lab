#pragma once

#include "app.hpp"

#include <SDL.h>
#include <algorithm>
#include <iterator>

namespace zml {

inline Key map_sdl_key(SDL_Keycode code)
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
    case SDLK_6: return Key::six;
    case SDLK_BACKSPACE: return Key::backspace;
    default: return Key::none;
    }
}

inline bool handle_sdl_input(App& app, const SDL_Event& event)
{
    if (event.type == SDL_KEYDOWN) {
        const Key key = map_sdl_key(event.key.keysym.sym);
        const bool editing_key = key == Key::enter || key == Key::back || key == Key::backspace;
        return (!app.wants_text() || editing_key) && (!event.key.repeat || app.repeats(key)) &&
               app.dispatch(key);
    }
    if (event.type == SDL_TEXTINPUT && app.wants_text()) {
        const auto* end = std::find(std::begin(event.text.text), std::end(event.text.text), '\0');
        return app.accept_text({event.text.text, static_cast<std::size_t>(end - event.text.text)});
    }
    return false;
}

} // namespace zml

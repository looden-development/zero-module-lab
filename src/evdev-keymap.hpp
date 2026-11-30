#pragma once

#include "app.hpp"

#include <linux/input-event-codes.h>

namespace zml {

inline Key map_evdev_key(unsigned code)
{
    switch (code) {
    case KEY_F: case KEY_W: case KEY_UP: return Key::up;
    case KEY_X: case KEY_S: case KEY_DOWN: return Key::down;
    case KEY_Z: case KEY_A: case KEY_LEFT: return Key::left;
    case KEY_C: case KEY_D: case KEY_RIGHT: return Key::right;
    case KEY_ENTER: case KEY_KPENTER: return Key::enter;
    case KEY_ESC: return Key::back;
    case KEY_1: return Key::one;
    case KEY_2: return Key::two;
    case KEY_3: return Key::three;
    case KEY_4: return Key::four;
    case KEY_5: return Key::five;
    default: return Key::none;
    }
}

} // namespace zml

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
    case KEY_6: return Key::six;
    case KEY_BACKSPACE: return Key::backspace;
    default: return Key::none;
    }
}

// Keycodes follow the vendor Cardputer Zero v5 base and Sym layers, not a desktop layout.
class EvdevTextKeys {
public:
    char update(unsigned code, int value)
    {
        const bool down = value != 0;
        switch (code) {
        case KEY_LEFTSHIFT: left_shift_ = down; return 0;
        case KEY_RIGHTSHIFT: right_shift_ = down; return 0;
        case KEY_LEFTCTRL: case KEY_RIGHTCTRL: control_ = down; return 0;
        case KEY_LEFTALT: case KEY_RIGHTALT: alt_ = down; return 0;
        default: break;
        }
        if (!down || control_ || alt_) return 0;
        const bool shift = left_shift_ || right_shift_;
        if (code == KEY_SPACE) return shift ? '_' : ' ';
        if (code == KEY_KPMINUS) return '-'; // Sym+U on the built-in keyboard.
        if (code == KEY_MINUS) return shift ? '_' : '-';
        if (code >= KEY_1 && code <= KEY_0) return shift ? 0 : "1234567890"[code - KEY_1];
        char letter = 0;
        if (code >= KEY_Q && code <= KEY_P) letter = "qwertyuiop"[code - KEY_Q];
        if (code >= KEY_A && code <= KEY_L) letter = "asdfghjkl"[code - KEY_A];
        if (code >= KEY_Z && code <= KEY_M) letter = "zxcvbnm"[code - KEY_Z];
        return letter && shift ? static_cast<char>(letter - 'a' + 'A') : letter;
    }

private:
    bool left_shift_ = false;
    bool right_shift_ = false;
    bool control_ = false;
    bool alt_ = false;
};

inline bool handle_evdev_key(App& app, EvdevTextKeys& text_keys, unsigned code, int value)
{
    const auto character = text_keys.update(code, value);
    const auto key = map_evdev_key(code);
    if (app.wants_text()) {
        if (character) return app.accept_text({&character, 1});
        if (key != Key::enter && key != Key::back && key != Key::backspace) return false;
    }
    return (value == 1 || (value == 2 && app.repeats(key))) && app.dispatch(key);
}

} // namespace zml

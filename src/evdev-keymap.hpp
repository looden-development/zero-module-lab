#pragma once

#include "app.hpp"

#include <array>
#include <cstdint>
#include <linux/input-event-codes.h>
#include <string_view>

struct xkb_state;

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

inline constexpr char cardputer_keymap[] = "/usr/share/keymaps/tca8418_keypad_m5stack_keymap.map";

// The driver selects the layer. The vendor map and XKB translate its evdev events.
class EvdevTextKeys {
public:
    EvdevTextKeys() = default; // Navigation only.
    explicit EvdevTextKeys(const char* map_path);
    ~EvdevTextKeys();
    EvdevTextKeys(const EvdevTextKeys&) = delete;
    EvdevTextKeys& operator=(const EvdevTextKeys&) = delete;

    const char* error() const { return error_; }
    void reset_state();
    // The returned UTF-8 is valid until the next event.
    std::string_view update(unsigned code, int value);

private:
    std::array<std::uint32_t, KEY_CNT> symbols_{};
    xkb_state* state_ = nullptr;
    const char* error_ = nullptr;
    char text_[8]{};
};

bool handle_evdev_key(App& app, EvdevTextKeys& text_keys, unsigned code, int value);

} // namespace zml

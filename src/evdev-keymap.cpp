#include "evdev-keymap.hpp"

#include <fstream>
#include <sstream>
#include <xkbcommon/xkbcommon.h>

namespace zml {

EvdevTextKeys::EvdevTextKeys(const char* map_path)
{
    std::ifstream map(map_path);
    if (!map) {
        error_ = "could not open vendor keymap";
        return;
    }

    error_ = "invalid vendor keymap";
    for (std::string line; std::getline(map, line);) {
        const auto comment = line.find('#');
        if (comment != std::string::npos) line.resize(comment);
        std::istringstream entry(line);
        std::string field, symbol, extra;
        unsigned code = 0;
        char equals = 0;
        if (!(entry >> field)) continue;
        if (field != "keycode" || !(entry >> code >> equals >> symbol) || equals != '=' ||
            code >= symbols_.size() || symbols_[code] || (entry >> extra)) return;
        const auto sym = xkb_keysym_from_name(symbol.c_str(), XKB_KEYSYM_NO_FLAGS);
        const auto ch = xkb_keysym_to_utf32(sym);
        if (ch < 32 || ch == 127) return;
        symbols_[code] = sym;
    }
    // Confirm the observed native symbol codes before allowing the XKB fallback.
    if (map.bad() || !map.eof() || symbols_[70] != XKB_KEY_underscore ||
        symbols_[71] != XKB_KEY_minus || symbols_[74] != XKB_KEY_bracketleft) return;

    error_ = "could not initialize XKB evdev/us";
    auto* context = xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES);
    if (!context) return;
    const xkb_rule_names rules{"evdev", nullptr, "us", nullptr, nullptr};
    auto* keymap = xkb_keymap_new_from_names(context, &rules, XKB_KEYMAP_COMPILE_NO_FLAGS);
    xkb_context_unref(context);
    if (!keymap) return;
    state_ = xkb_state_new(keymap);
    xkb_keymap_unref(keymap);
    if (state_) error_ = nullptr;
}

EvdevTextKeys::~EvdevTextKeys()
{
    xkb_state_unref(state_);
}

void EvdevTextKeys::reset_state()
{
    if (!state_) return;
    auto* fresh = xkb_state_new(xkb_state_get_keymap(state_));
    xkb_state_unref(state_);
    state_ = fresh;
    if (!state_) error_ = "could not reset XKB state";
}

std::string_view EvdevTextKeys::update(unsigned code, int value)
{
    if (!state_ || code >= symbols_.size() || value < 0 || value > 2) return {};
    text_[0] = '\0';
    if (const auto sym = symbols_[code]) {
        // Vendor overrides are already layer-resolved and must not affect XKB state.
        if (value) xkb_keysym_to_utf8(sym, text_, sizeof text_);
    } else {
        constexpr unsigned evdev_offset = 8; // XKB evdev keycodes start at 8.
        const auto key = code + evdev_offset;
        const int length = value ? xkb_state_key_get_utf8(state_, key, text_, sizeof text_) : 0;
        if (value != 2) xkb_state_update_key(state_, key, value ? XKB_KEY_DOWN : XKB_KEY_UP);
        if (length <= 0 || length >= static_cast<int>(sizeof text_)) return {};
    }
    const auto first = static_cast<unsigned char>(text_[0]);
    return first >= 32 && first != 127 ? std::string_view{text_} : std::string_view{};
}

bool handle_evdev_key(App& app, EvdevTextKeys& text_keys, unsigned code, int value)
{
    const auto text = text_keys.update(code, value);
    const auto key = map_evdev_key(code);
    if (app.wants_text()) {
        if (key != Key::enter && key != Key::back && key != Key::backspace) {
            return !text.empty() && app.accept_text(text);
        }
    }
    return (value == 1 || (value == 2 && app.repeats(key))) && app.dispatch(key);
}

} // namespace zml

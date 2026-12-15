#include "app.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <type_traits>
#include <utility>

namespace zml {
namespace {

int cycle(int index, int direction, int size) { return (index + direction + size) % size; }

std::uint16_t le16(UnitReply reply, unsigned at = 0)
{
    return static_cast<std::uint16_t>(reply.bytes[at] | (reply.bytes[at + 1] << 8));
}

std::uint8_t byte(unsigned value) { return static_cast<std::uint8_t>(value); }

UnitReply word(std::uint16_t value) { return {{byte(value), byte(value >> 8)}, 2}; }

std::optional<bool> active_low(UnitReply reply)
{
    if (reply.size != 1 || reply.bytes[0] > 1) return {};
    return reply.bytes[0] == 0;
}

std::uint32_t rgb(unsigned red, unsigned green, unsigned blue)
{
    return (red << 16) | (green << 8) | blue;
}

std::uint32_t scale_rgb(std::uint32_t color, unsigned level, unsigned max)
{
    const auto channel = [=](unsigned shift) { return byte(color >> shift) * level / max; };
    return rgb(channel(16), channel(8), channel(0));
}

// Only the documented bytes used by these mocks. They never reach a bus.
constexpr std::uint8_t joy_axes = 0x00, joy_button = 0x20, joy_rgb = 0x30;
constexpr std::uint8_t scroll_position = 0x10, scroll_button = 0x20, scroll_rgb = 0x30,
                       scroll_reset = 0x40, scroll_delta = 0x50;
constexpr std::uint8_t step_display = 0x10, step_display_level = 0x20, step_led_level = 0x41, step_rgb = 0x50;
constexpr std::uint8_t byte_level = 0x10, byte_rgb = 0x20;

} // namespace

std::optional<JoystickReading> decode_joystick(UnitReply axes, UnitReply button)
{
    const auto pressed = active_low(button);
    if (axes.size != 4 || !pressed) return {};
    return JoystickReading{le16(axes), le16(axes, 2), *pressed};
}

int joystick_percent(std::uint16_t raw)
{
    // Round to the nearest percent over the full documented unsigned range.
    return (static_cast<int>(raw) * 200 + 32767) / 65535 - 100;
}

UnitWrite joystick_rgb_write(std::uint32_t color)
{
    return {joy_rgb, {{byte(color), byte(color >> 8), byte(color >> 16), 0}, 4}};
}

UnitWrite scroll_rgb_write(std::uint32_t color)
{
    return {scroll_rgb, {{0, byte(color >> 16), byte(color >> 8), byte(color)}, 4}};
}

JoystickMock::JoystickMock() { sample(); }
JoystickMock::JoystickMock(LedPreset led) : preset_(led.index), color_(led.color()) { sample(); }

UnitReply JoystickMock::reply(std::uint8_t reg) const
{
    if (reg == joy_button) return {{byte(!pressed_)}, 1};
    if (reg != joy_axes) return {};
    constexpr std::uint16_t center = 32768, high = 65535;
    const std::uint16_t x = scenario_ == 1 ? 0 : scenario_ == 2 ? high : center;
    const std::uint16_t y = scenario_ == 3 ? 0 : scenario_ == 4 ? high : center;
    return {{byte(x), byte(x >> 8), byte(y), byte(y >> 8)}, scenario_ == 5 ? 2U : 4U};
}

void JoystickMock::sample() { reading_ = decode_joystick(reply(joy_axes), reply(joy_button)); }

bool JoystickMock::write(UnitWrite command)
{
    const auto& data = command.payload;
    if (command.reg != joy_rgb || data.size != 4 || data.bytes[3] != 0) return false;
    color_ = rgb(data.bytes[2], data.bytes[1], data.bytes[0]);
    return true;
}

bool JoystickMock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) {
        scenario_ = cycle(scenario_, direction, scenarios.size());
        sample();
    } else if (row == 1 && enter && reading_) {
        pressed_ = !pressed_;
        sample();
    } else if (row == 2 && direction && reading_) {
        preset_ = cycle(preset_, direction, unit_presets.size());
        return write(joystick_rgb_write(unit_presets[preset_].color));
    } else return false;
    return true;
}

std::optional<int> decode_scroll_count(UnitReply reply)
{
    if (reply.size != 2) return {};
    const int value = le16(reply);
    return value < 32768 ? value : value - 65536;
}

ScrollMock::ScrollMock() { sample(); }
ScrollMock::ScrollMock(LedPreset led) : preset_(led.index), color_(led.color()) { sample(); }

UnitReply ScrollMock::reply(std::uint8_t reg)
{
    if (scenario_ == 3) return {};
    if (reg == scroll_position) return word(counter_);
    if (reg == scroll_delta) return word(std::exchange(delta_, 0));
    if (reg == scroll_button) return {{byte(!contact_)}, 1};
    return {};
}

void ScrollMock::sample()
{
    position_ = decode_scroll_count(reply(scroll_position));
    movement_ = decode_scroll_count(reply(scroll_delta)).value_or(0);
    pressed_ = active_low(reply(scroll_button)).value_or(false);
}

bool ScrollMock::write(UnitWrite command)
{
    const auto& data = command.payload;
    if (command.reg == scroll_reset && data.size == 1 && data.bytes[0] == 1) {
        counter_ = delta_ = 0;
        return true;
    }
    if (command.reg != scroll_rgb || data.size != 4 || data.bytes[0] != 0) return false;
    color_ = rgb(data.bytes[1], data.bytes[2], data.bytes[3]);
    return true;
}

bool ScrollMock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) {
        scenario_ = cycle(scenario_, direction, scenarios.size());
        counter_ = scenario_ == 1 ? 32767 : scenario_ == 2 ? 32768 : 0;
        delta_ = 0;
        sample();
    } else if (row == 1 && direction && position_) {
        // Unsigned modulo arithmetic avoids signed overflow across either limit.
        counter_ = static_cast<std::uint16_t>(counter_ + direction);
        delta_ = static_cast<std::uint16_t>(delta_ + direction);
        sample();
    } else if (row == 2 && enter && position_) {
        contact_ = !contact_;
        sample();
    } else if (row == 3 && enter && position_) {
        if (!write({scroll_reset, {{1}, 1}})) return false;
        sample();
    } else if (row == 4 && direction && position_) {
        preset_ = cycle(preset_, direction, unit_presets.size());
        return write(scroll_rgb_write(unit_presets[preset_].color));
    } else return false;
    return true;
}

std::optional<unsigned> decode_step16(UnitReply reply)
{
    if (reply.size != 1 || reply.bytes[0] >= 16) return {};
    return reply.bytes[0];
}

std::uint8_t step16_segments(unsigned position)
{
    // Segments a–g of a standard hexadecimal seven-segment preview.
    constexpr std::array<std::uint8_t, 16> segments{
        0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0x77, 0x7c, 0x39, 0x5e, 0x79, 0x71};
    return position < segments.size() ? segments[position] : 0;
}

Step16Mock::Step16Mock(LedPreset led) : preset_(led.index), color_(led.color()) {}

bool Step16Mock::write(UnitWrite command)
{
    const auto& data = command.payload;
    if (command.reg == step_rgb && data.size == 3) {
        color_ = rgb(data.bytes[0], data.bytes[1], data.bytes[2]);
        return true;
    }
    if (data.size != 1) return false;
    const auto value = data.bytes[0];
    if (command.reg == step_display && (value == 0 || value == 0xfe)) display_ = value != 0;
    else if (command.reg == step_display_level && value <= 100) display_level_ = value;
    else if (command.reg == step_led_level && value <= 100) led_level_ = value;
    else return false;
    return true;
}

bool Step16Mock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) {
        const auto value = decode_step16({{byte(cycle(position_, direction, 16))}, 1});
        if (!value) return false;
        position_ = *value;
        return true;
    }
    if (row == 1 && (direction || enter)) {
        return write({step_display, {{byte(display_ ? 0 : 0xfe)}, 1}});
    }
    if (row == 2 && direction) {
        const int next = std::clamp(display_level_ + direction * 5, 0, 100);
        return next != display_level_ && write({step_display_level, {{byte(next)}, 1}});
    }
    if (row == 3 && direction) {
        preset_ = cycle(preset_, direction, unit_presets.size());
        const auto color = unit_presets[preset_].color;
        return write({step_rgb, {{byte(color >> 16), byte(color >> 8), byte(color)}, 3}});
    }
    if (row == 4 && direction) {
        const int next = std::clamp(led_level_ + direction * 5, 0, 100);
        return next != led_level_ && write({step_led_level, {{byte(next)}, 1}});
    }
    return false;
}

std::uint32_t Step16Mock::indicator() const { return scale_rgb(color_, led_level_, 100); }

std::optional<UnitWrite> bytebutton_rgb_write(unsigned led, std::uint32_t color)
{
    if (led >= ByteButtonMock::leds) return {};
    return UnitWrite{byte(byte_rgb + led * 4), {{byte(color), byte(color >> 8), byte(color >> 16), 0}, 4}};
}

std::optional<std::uint8_t> decode_bytebutton(UnitReply reply)
{
    if (reply.size != 1) return {};
    // The firmware packs the raw GPIO levels. Each switch pulls its line low.
    return byte(~reply.bytes[0]);
}

ByteButtonMock::ByteButtonMock(LedPreset led)
{
    for (auto& pixel : pixels_) {
        pixel.preset = led.index;
        pixel.color = led.color();
    }
}

bool ByteButtonMock::write(UnitWrite command)
{
    const auto& data = command.payload;
    if (command.reg >= byte_level && command.reg < byte_level + leds && data.size == 1) {
        pixels_[command.reg - byte_level].level = data.bytes[0];
        return true;
    }
    if (command.reg >= byte_rgb && command.reg < byte_rgb + leds * 4 &&
        (command.reg - byte_rgb) % 4 == 0 && data.size == 4 && data.bytes[3] == 0) {
        pixels_[(command.reg - byte_rgb) / 4].color = rgb(data.bytes[2], data.bytes[1], data.bytes[0]);
        return true;
    }
    return false;
}

void ByteButtonMock::sample()
{
    const auto next = decode_bytebutton({{byte(~mock_pressed_)}, scenario_ == 3 ? 0U : 1U});
    changed_ = reading_ && next ? *reading_ ^ *next : 0;
    reading_ = next;
}

bool ByteButtonMock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) {
        scenario_ = cycle(scenario_, direction, scenarios.size());
        constexpr std::array<std::uint8_t, 4> masks{0x00, 0x55, 0xff, 0x00};
        mock_pressed_ = masks[scenario_];
        sample();
    } else if (row == 1 && direction) {
        button_ = cycle(button_, direction, buttons);
    } else if (row == 1 && enter && reading_) {
        mock_pressed_ ^= 1U << button_;
        sample();
    } else if (row == 2 && direction) {
        led_ = cycle(led_, direction, leds);
    } else if (row == 3 && direction && reading_) {
        auto& preset = pixels_[led_].preset;
        preset = cycle(preset, direction, unit_presets.size());
        return write(*bytebutton_rgb_write(led_, unit_presets[preset].color));
    } else if (row == 4 && direction && reading_) {
        const int level = pixels_[led_].level;
        const int next = std::clamp(level + direction, 0, 255);
        return next != level && write({byte(byte_level + led_), {{byte(next)}, 1}});
    } else return false;
    return true;
}

std::uint32_t ByteButtonMock::preview(unsigned led) const
{
    if (led >= pixels_.size()) return 0;
    return scale_rgb(pixels_[led].color, pixels_[led].level, 255);
}

void DualButtonMock::refresh(UnitTime now)
{
    next_.reset();
    for (auto& button : buttons_) {
        if (!button.pressed) continue;
        button.held = std::chrono::duration_cast<std::chrono::milliseconds>(now - button.started);
        next_ = now + std::chrono::milliseconds(100);
    }
}

bool DualButtonMock::handle(int row, bool enter, UnitTime now)
{
    if (!enter || row < 0 || row >= fields) return false;
    if (row == 2) {
        buttons_ = {};
    } else {
        refresh(now);
        auto& button = buttons_[row];
        button.pressed = !button.pressed;
        if (button.pressed) {
            button.started = now;
            if (button.count < std::numeric_limits<std::uint32_t>::max()) ++button.count;
        }
    }
    refresh(now);
    return true;
}

bool DualButtonMock::advance(UnitTime now)
{
    if (!next_ || now < *next_) return false;
    refresh(now);
    return true;
}

RgbMock::RgbMock(LedPreset led)
{
    for (auto& pixel : draft_) pixel.color = led.color();
}

std::uint32_t RgbMock::preview() const { return scale_rgb(draft().color, draft().level, 255); }

int RgbMock::channel(unsigned index) const
{
    return index < 3 ? byte(draft().color >> (16 - index * 8)) : 0;
}

std::string_view RgbMock::preset_label() const
{
    for (const auto& preset : unit_presets) if (preset.color == draft().color) return preset.label;
    return "Custom";
}

bool RgbMock::handle(int row, int direction, bool enter)
{
    auto& pixel = draft_[led_];
    if (row == 0 && direction) {
        led_ = cycle(led_, direction, leds);
    } else if (row == 1 && direction) {
        const auto preset = std::find_if(unit_presets.begin(), unit_presets.end(),
                                        [&](const auto& item) { return item.color == pixel.color; });
        const int from = preset == unit_presets.end() ? 0 : static_cast<int>(preset - unit_presets.begin());
        pixel.color = unit_presets[cycle(from, direction, unit_presets.size())].color;
    } else if (row >= 2 && row <= 4 && direction) {
        const int level = channel(row - 2);
        const int next = std::clamp(level + direction, 0, 255);
        if (next == level) return false;
        const unsigned shift = 8 * (4 - row);
        pixel.color = (pixel.color & ~(255U << shift)) | (static_cast<unsigned>(next) << shift);
    } else if (row == 5 && direction) {
        const int next = std::clamp(pixel.level + direction, 0, 255);
        if (next == pixel.level) return false;
        pixel.level = next;
    } else if (row == 6 && enter) {
        applied_[led_] = preview();
    } else if (row == 7 && enter) {
        applied_.fill(0);
    } else return false;
    return true;
}

namespace {
template<class Model, class Setting>
Model configured(const UnitSetting& setting)
{
    if (const auto* value = std::get_if<Setting>(&setting)) return Model(*value);
    return Model{};
}

UnitMockState make_mock(ModuleType type, const UnitSetting& setting)
{
    switch (type) {
    case ModuleType::scroll: return configured<ScrollMock, LedPreset>(setting);
    case ModuleType::step16: return configured<Step16Mock, LedPreset>(setting);
    case ModuleType::bytebutton: return configured<ByteButtonMock, LedPreset>(setting);
    case ModuleType::dual_button: return DualButtonMock{};
    case ModuleType::rgb: return configured<RgbMock, LedPreset>(setting);
    case ModuleType::pahub: return configured<PaHubMock, PaHubMask>(setting);
    case ModuleType::extio: return configured<ExtIoMock, ExtMode>(setting);
    case ModuleType::flashlight: return configured<FlashLightMock, FlashMode>(setting);
    case ModuleType::infrared: return InfraredMock{};
    case ModuleType::lora: return configured<LoraMock, LoraBandwidth>(setting);
    default:
        assert(type == ModuleType::joystick2);
        return configured<JoystickMock, LedPreset>(setting);
    }
}
} // namespace

UnitMock::UnitMock(ModuleType type, UnitSetting setting) : state_(make_mock(type, setting)) {}

bool UnitMock::handle(Key key, UnitTime now)
{
    const int vertical = key == Key::up ? -1 : key == Key::down ? 1 : 0;
    const int direction = key == Key::left ? -1 : key == Key::right ? 1 : 0;
    return std::visit([&](auto& model) {
        if (vertical) {
            const int next = std::clamp(row_ + vertical, 0, model.fields - 1);
            return std::exchange(row_, next) != next;
        }
        using Model = std::decay_t<decltype(model)>;
        if constexpr (std::is_same_v<Model, DualButtonMock>) {
            return model.handle(row_, key == Key::enter, now);
        } else if constexpr (std::is_same_v<Model, FlashLightMock> || std::is_same_v<Model, LoraMock>) {
            return model.handle(row_, direction, key == Key::enter, now);
        } else {
            return model.handle(row_, direction, key == Key::enter);
        }
    }, state_);
}

bool UnitMock::advance(UnitTime now)
{
    if (auto* dual = std::get_if<DualButtonMock>(&state_)) return dual->advance(now);
    if (auto* flash = std::get_if<FlashLightMock>(&state_)) return flash->advance(now);
    if (auto* radio = std::get_if<LoraMock>(&state_)) return radio->advance(now);
    return false;
}

std::optional<UnitTime> UnitMock::wakeup() const
{
    if (const auto* dual = std::get_if<DualButtonMock>(&state_)) return dual->wakeup();
    if (const auto* flash = std::get_if<FlashLightMock>(&state_)) return flash->wakeup();
    if (const auto* radio = std::get_if<LoraMock>(&state_)) return radio->wakeup();
    return {};
}

} // namespace zml

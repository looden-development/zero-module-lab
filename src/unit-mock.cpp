#include "app.hpp"

#include <algorithm>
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

// Only the documented bytes used by these mocks. They never reach a bus.
constexpr std::uint8_t joy_axes = 0x00, joy_button = 0x20, joy_rgb = 0x30;
constexpr std::uint8_t scroll_position = 0x10, scroll_button = 0x20, scroll_rgb = 0x30,
                       scroll_reset = 0x40, scroll_delta = 0x50;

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

UnitMock::UnitMock(ModuleType type)
{
    if (type == ModuleType::scroll) state_.emplace<ScrollMock>();
}

bool UnitMock::handle(Key key)
{
    const int vertical = key == Key::up ? -1 : key == Key::down ? 1 : 0;
    const int direction = key == Key::left ? -1 : key == Key::right ? 1 : 0;
    return std::visit([&](auto& model) {
        if (vertical) {
            const int next = std::clamp(row_ + vertical, 0, model.fields - 1);
            return std::exchange(row_, next) != next;
        }
        return model.handle(row_, direction, key == Key::enter);
    }, state_);
}

} // namespace zml

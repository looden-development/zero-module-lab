#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>

namespace zml {

enum class Key;
enum class ModuleType { catalog_only, envii, joystick2, scroll };

struct UnitPreset { std::string_view label, token; std::uint32_t color; };
inline constexpr std::array unit_presets{
    UnitPreset{"Off", "off", 0x000000}, UnitPreset{"Red", "red", 0xff0000},
    UnitPreset{"Green", "green", 0x00ff00}, UnitPreset{"Blue", "blue", 0x0000ff},
    UnitPreset{"White", "white", 0xffffff}, UnitPreset{"Amber", "amber", 0xff8000},
};

// A bounded simulated I2C reply. No filesystem, device handle or bus backend.
struct UnitReply {
    std::array<std::uint8_t, 4> bytes{};
    unsigned size = 0;
};

struct UnitWrite { std::uint8_t reg; UnitReply payload; };
UnitWrite joystick_rgb_write(std::uint32_t color);
UnitWrite scroll_rgb_write(std::uint32_t color);

struct JoystickReading { std::uint16_t x, y; bool pressed; };
std::optional<JoystickReading> decode_joystick(UnitReply axes, UnitReply button);
int joystick_percent(std::uint16_t raw);

struct JoystickMock {
    static constexpr int fields = 3;
    static constexpr std::array<std::string_view, 6> scenarios{
        "Center", "Left extreme", "Right extreme", "Up extreme", "Down extreme", "Short reply"};
    JoystickMock();
    bool handle(int row, int direction, bool enter);
    int scenario() const { return scenario_; }
    const std::optional<JoystickReading>& reading() const { return reading_; }
    int preset() const { return preset_; }
    std::uint32_t color() const { return color_; }

private:
    UnitReply reply(std::uint8_t reg) const;
    void sample();
    bool write(UnitWrite command);
    int scenario_ = 0;
    bool pressed_ = false;
    int preset_ = 0;
    std::uint32_t color_ = 0;
    std::optional<JoystickReading> reading_;
};

std::optional<int> decode_scroll_count(UnitReply reply);

struct ScrollMock {
    static constexpr int fields = 5;
    static constexpr std::array<std::string_view, 4> scenarios{
        "Normal", "Positive limit", "Negative limit", "Short reply"};
    ScrollMock();
    bool handle(int row, int direction, bool enter);
    int scenario() const { return scenario_; }
    std::optional<int> position() const { return position_; }
    int movement() const { return movement_; }
    bool pressed() const { return pressed_; }
    int preset() const { return preset_; }
    std::uint32_t color() const { return color_; }

private:
    UnitReply reply(std::uint8_t reg);
    void sample();
    bool write(UnitWrite command);
    int scenario_ = 0;
    std::uint16_t counter_ = 0, delta_ = 0;
    bool contact_ = false, pressed_ = false;
    int movement_ = 0;
    int preset_ = 0;
    std::uint32_t color_ = 0;
    std::optional<int> position_;
};

class UnitMock {
public:
    explicit UnitMock(ModuleType type);
    bool handle(Key key);
    int row() const { return row_; }
    const auto& state() const { return state_; }

private:
    std::variant<JoystickMock, ScrollMock> state_;
    int row_ = 0;
};

} // namespace zml

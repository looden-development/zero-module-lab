#pragma once

#include "unit-i2c-mocks.hpp"
#include "unit-signal-mocks.hpp"
#include "unit-radio-mock.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>

namespace zml {

enum class Key;
enum class ModuleType { catalog_only, envii, joystick2, scroll, step16, bytebutton, dual_button, rgb, pahub, extio, flashlight, infrared, lora };

struct UnitPreset { std::string_view label, token; std::uint32_t color; };
inline constexpr std::array unit_presets{
    UnitPreset{"Off", "off", 0x000000}, UnitPreset{"Red", "red", 0xff0000},
    UnitPreset{"Green", "green", 0x00ff00}, UnitPreset{"Blue", "blue", 0x0000ff},
    UnitPreset{"White", "white", 0xffffff}, UnitPreset{"Amber", "amber", 0xff8000},
};

struct LedPreset {
    explicit LedPreset(int value) : index(value >= 0 && value < static_cast<int>(unit_presets.size()) ? value : 0) {}
    const int index;
    std::uint32_t color() const { return unit_presets[index].color; }
};

using UnitSetting = std::variant<std::monostate, LedPreset, PaHubMask, ExtMode, FlashMode, LoraBandwidth>;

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
    explicit JoystickMock(LedPreset led);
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
    explicit ScrollMock(LedPreset led);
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

std::optional<unsigned> decode_step16(UnitReply reply);
std::uint8_t step16_segments(unsigned position);
std::optional<UnitWrite> bytebutton_rgb_write(unsigned led, std::uint32_t color);
std::optional<std::uint8_t> decode_bytebutton(UnitReply reply);

struct Step16Mock {
    static constexpr int fields = 5;
    Step16Mock() = default;
    explicit Step16Mock(LedPreset led);
    bool handle(int row, int direction, bool enter);
    unsigned position() const { return position_; }
    bool display() const { return display_; }
    int display_level() const { return display_level_; }
    int preset() const { return preset_; }
    int led_level() const { return led_level_; }
    std::uint32_t indicator() const;

private:
    bool write(UnitWrite command);
    unsigned position_ = 0;
    bool display_ = true;
    int display_level_ = 50;
    int preset_ = 0, led_level_ = 50;
    std::uint32_t color_ = 0;
};

struct ByteButtonMock {
    static constexpr int fields = 5, buttons = 8, leds = 9;
    static constexpr std::array<std::string_view, 4> scenarios{
        "Released", "Alternating", "All pressed", "No reply"};
    struct Pixel { int preset = 0; int level = 255; std::uint32_t color = 0; };
    ByteButtonMock() = default;
    explicit ByteButtonMock(LedPreset led);
    bool handle(int row, int direction, bool enter);
    int scenario() const { return scenario_; }
    int button() const { return button_; }
    int led() const { return led_; }
    const Pixel& pixel() const { return pixels_[led_]; }
    std::optional<std::uint8_t> pressed() const { return reading_; }
    std::uint8_t changed() const { return changed_; }
    std::uint32_t preview(unsigned led) const;

private:
    bool write(UnitWrite command);
    void sample();
    int scenario_ = 0, button_ = 0, led_ = 0;
    std::uint8_t mock_pressed_ = 0, changed_ = 0;
    std::optional<std::uint8_t> reading_ = 0;
    std::array<Pixel, leds> pixels_{};
};

struct DualButtonMock {
    static constexpr int fields = 3;
    struct Button {
        bool pressed = false;
        std::uint32_t count = 0;
        UnitTime started{};
        std::chrono::milliseconds held{};
    };
    bool handle(int row, bool enter, UnitTime now);
    bool advance(UnitTime now);
    std::optional<UnitTime> wakeup() const { return next_; }
    const auto& buttons() const { return buttons_; }

private:
    void refresh(UnitTime now);
    std::array<Button, 2> buttons_{};
    std::optional<UnitTime> next_;
};

struct RgbMock {
    static constexpr int fields = 8, leds = 3;
    struct Pixel { std::uint32_t color = 0; int level = 255; };
    RgbMock() = default;
    explicit RgbMock(LedPreset led);
    bool handle(int row, int direction, bool enter);
    int led() const { return led_; }
    const Pixel& draft() const { return draft_[led_]; }
    std::uint32_t preview() const;
    const auto& applied() const { return applied_; }
    std::string_view preset_label() const;
    int channel(unsigned index) const;

private:
    int led_ = 0;
    std::array<Pixel, leds> draft_{};
    std::array<std::uint32_t, leds> applied_{};
};

using UnitMockState = std::variant<JoystickMock, ScrollMock, Step16Mock, ByteButtonMock, DualButtonMock,
                                   RgbMock, PaHubMock, ExtIoMock, FlashLightMock, InfraredMock, LoraMock>;

class UnitMock {
public:
    explicit UnitMock(ModuleType type, UnitSetting setting = {});
    bool handle(Key key, UnitTime now);
    bool advance(UnitTime now);
    std::optional<UnitTime> wakeup() const;
    int row() const { return row_; }
    const auto& state() const { return state_; }

private:
    UnitMockState state_;
    int row_ = 0;
};

} // namespace zml

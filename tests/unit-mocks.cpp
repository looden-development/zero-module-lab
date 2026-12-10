#include "app.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using namespace zml;

void check(bool condition, const char* message)
{
    if (condition) return;
    std::cerr << message << '\n';
    std::exit(1);
}

void joystick()
{
    const auto sample = decode_joystick({{0x34, 0x12, 0xcd, 0xab}, 4}, {{0}, 1});
    check(sample && sample->x == 0x1234 && sample->y == 0xabcd && sample->pressed,
          "Joystick unsigned little endian and active-low button");
    check(!decode_joystick({{}, 3}, {{0}, 1}) && !decode_joystick({{}, 4}, {{2}, 1}),
          "Joystick rejects incomplete axes and invalid button");
    check(joystick_percent(0) == -100 && joystick_percent(32768) == 0 && joystick_percent(65535) == 100,
          "Normalize joystick independently of raw reading");
    const auto color = joystick_rgb_write(0x123456);
    check(color.reg == 0x30 && color.payload.size == 4 &&
          color.payload.bytes == std::array<std::uint8_t, 4>{0x56, 0x34, 0x12, 0}, "Joystick BGR reserved-byte frame");
    JoystickMock mock;
    check(mock.reading()->x == 32768 && !mock.reading()->pressed, "Joystick starts centered and released");
    for (int i = 0; i < 4; ++i) {
        check(mock.handle(0, 1, false) && mock.reading(), "Joystick moves to documented extreme");
        const auto axis = i < 2 ? mock.reading()->x : mock.reading()->y;
        check(axis == (i % 2 ? 65535 : 0), "Joystick reaches both extremes on both axes");
    }
    check(mock.handle(1, 0, true) && mock.reading()->pressed && mock.handle(2, 1, false) &&
          mock.color() == 0xff0000, "Joystick toggles button and previews color");
    check(mock.handle(0, 1, false) && !mock.reading() && !mock.handle(2, 1, false), "Joystick shows fault without stale sample");
    check(mock.handle(0, 1, false) && mock.reading()->x == 32768, "Joystick recovers");
}

void scroll()
{
    check(decode_scroll_count({{0x00, 0x80}, 2}) == -32768 &&
          decode_scroll_count({{0xff, 0x7f}, 2}) == 32767 && !decode_scroll_count({{}, 1}),
          "Scroll signed little endian and short reply");
    const auto color = scroll_rgb_write(0x123456);
    check(color.reg == 0x30 && color.payload.size == 4 &&
          color.payload.bytes == std::array<std::uint8_t, 4>{0, 0x12, 0x34, 0x56}, "Scroll reserved byte followed by RGB");
    ScrollMock mock;
    check(mock.handle(0, 1, false) && mock.position() == 32767 &&
          mock.handle(1, 1, false) && mock.position() == -32768 && mock.movement() == 1,
          "Scroll positive rollover retains positive movement");
    check(mock.handle(1, -1, false) && mock.position() == 32767 && mock.movement() == -1,
          "Scroll reverse rollover retains negative movement");
    check(mock.handle(2, 0, true) && mock.pressed() && mock.movement() == 0,
          "Scroll active-low button and read-cleared delta");
    check(mock.handle(3, 0, true) && mock.position() == 0 && mock.movement() == 0,
          "Scroll reset clears count and delta");
    check(mock.handle(4, -1, false) && mock.color() == 0xff8000, "Scroll RGB channel order");
    check(mock.handle(0, -1, false) && mock.handle(0, -1, false) && !mock.position() &&
          !mock.handle(1, 1, false) && mock.handle(0, 1, false) && mock.position() == 0,
          "Scroll read failure is explicit and recoverable");
}

void step16()
{
    Step16Mock mock;
    for (unsigned position = 0; position < 16; ++position) {
        check(decode_step16({{static_cast<std::uint8_t>(position)}, 1}) == position &&
              mock.position() == position && step16_segments(position) != 0, "Step16 covers every hex digit");
        check(mock.handle(0, 1, false), "Step16 rotates one detent");
    }
    check(mock.position() == 0 && mock.handle(0, -1, false) && mock.position() == 15 &&
          !decode_step16({{16}, 1}) && !decode_step16({{}, 0}) && step16_segments(16) == 0,
          "Step16 wraps both ways and rejects invalid replies");
    check(mock.display() && mock.handle(1, 0, true) && !mock.display() && mock.position() == 15,
          "Step16 display control does not change rotary position");
    for (int i = 0; i < 10; ++i) check(mock.handle(2, 1, false), "Step16 display brightens");
    check(!mock.handle(2, 1, false) && mock.display_level() == 100 && mock.led_level() == 50,
          "Step16 bounds display level independently from indicator");
    check(mock.handle(3, 1, false) && mock.indicator() == 0x7f0000 && mock.handle(4, -1, false) &&
          mock.led_level() == 45 && mock.indicator() == 0x720000, "Step16 models its RGB brightness");
}

void bytebutton()
{
    const auto command = bytebutton_rgb_write(8, 0x123456);
    check(command && command->reg == 0x40 && command->payload.size == 4 &&
          command->payload.bytes == std::array<std::uint8_t, 4>{0x56, 0x34, 0x12, 0} &&
          !bytebutton_rgb_write(9, 0), "ByteButton RGB888 encoding and LED bound");
    check(decode_bytebutton({{0xa5}, 1}) == 0x5a && !decode_bytebutton({{}, 0}), "ByteButton active-low packed reply");
    ByteButtonMock mock;
    check(mock.handle(1, 0, true) && mock.pressed() == 1 && mock.changed() == 1 &&
          mock.handle(1, 1, false) && mock.handle(1, 0, true) && mock.pressed() == 3 && mock.changed() == 2,
          "ByteButton independently toggles and highlights multiple held buttons");
    check(mock.handle(2, -1, false) && mock.led() == 8 && mock.handle(3, -1, false) &&
          mock.preview(8) == 0xff8000 && mock.preview(0) == 0, "ByteButton controls the ninth LED separately");
    check(!mock.handle(4, 1, false) && mock.handle(4, -1, false) && mock.preview(8) == 0xfe7f00,
          "ByteButton brightness is bounded and scales channels");
    check(mock.handle(0, -1, false) && !mock.pressed() && mock.changed() == 0 && !mock.handle(1, 0, true) &&
          mock.handle(0, -1, false) && mock.pressed() == 0xff, "ByteButton reports lost reads, then recovers with an all-pressed fixture");
}

void dual_button()
{
    using namespace std::chrono_literals;
    const UnitTime now{10s};
    DualButtonMock mock;
    check(!mock.wakeup() && !mock.advance(now) && !mock.handle(3, true, now), "Dual Button waits when idle");
    check(mock.handle(0, true, now) && mock.buttons()[0].pressed && mock.buttons()[0].count == 1 &&
          mock.wakeup() == now + 100ms && !mock.advance(now + 50ms), "Dual Button schedules only while held");
    check(mock.handle(1, true, now + 350ms) && mock.advance(now + 500ms) &&
          mock.buttons()[0].held == 500ms && mock.buttons()[1].held == 150ms && mock.buttons()[1].count == 1,
          "Dual Button keeps independent elapsed times when both inputs are held");
    check(mock.handle(0, true, now + 615ms) && !mock.buttons()[0].pressed && mock.buttons()[0].held == 615ms &&
          mock.buttons()[1].pressed, "Dual Button records exact hold on release");
    check(mock.handle(1, true, now + 700ms) && mock.buttons()[1].held == 350ms && !mock.wakeup() &&
          !mock.advance(now + 1s), "Release of last button cancels timer and preserves counts");
    check(mock.handle(0, true, now + 1s) && mock.buttons()[0].count == 2 && mock.handle(2, true, now + 2s) &&
          mock.buttons()[0].count == 0 && mock.buttons()[1].held == 0ms && !mock.wakeup(), "Dual Button reset");
}

void unit_rgb()
{
    RgbMock mock;
    check(mock.applied() == std::array<std::uint32_t, 3>{} && mock.preview() == 0 &&
          !mock.handle(2, -1, false), "RGB begins with all LEDs off and clamps at zero");
    check(mock.handle(1, 1, false) && mock.preset_label() == "Red" && !mock.handle(2, 1, false) &&
          mock.handle(3, 1, false) && mock.handle(4, 1, false) && mock.channel(1) == 1 &&
          mock.preview() == 0xff0101 && mock.preset_label() == "Custom" && mock.applied()[0] == 0,
          "RGB edits independent channels without applying them");
    check(mock.handle(5, -1, false) && mock.preview() == 0xfe0000 && mock.handle(6, 0, true) &&
          mock.applied()[0] == 0xfe0000, "RGB previews brightness and applies only on Enter");
    check(mock.handle(0, -1, false) && mock.led() == 2 && mock.preview() == 0 &&
          mock.handle(1, -1, false) && mock.handle(6, 0, true) && mock.applied()[1] == 0 &&
          mock.applied()[2] == 0xff8000, "RGB selects all three LEDs independently");
    check(mock.handle(7, 0, true) && mock.applied() == std::array<std::uint32_t, 3>{} &&
          mock.preview() == 0xff8000, "RGB off clears only applied state and retains draft");
}

void lifecycle()
{
    App app({});
    check(app.dispatch(Key::one) && app.dispatch(Key::down) && app.dispatch(Key::enter) &&
          app.screen() == Screen::details && !app.unit_mock() && app.wait_ms() == -1,
          "Catalog details allocate no mock and schedule no work");
    check(app.dispatch(Key::enter) && app.unit_mock() && app.wait_ms() == -1 && !app.tick(),
          "Explicitly open input-driven mock");
    check(app.dispatch(Key::right) && app.dispatch(Key::backspace) && !app.unit_mock() &&
          app.screen() == Screen::details && app.wait_ms() == -1, "Backspace destroys mock state");
    check(app.dispatch(Key::enter) && std::get<JoystickMock>(app.unit_mock()->state()).scenario() == 0,
          "Reopening starts with fresh state");
    check(app.dispatch(Key::back) && app.dispatch(Key::back), "Back out to the catalog");
    while (modules[app.module_index()].type != ModuleType::dual_button) check(app.dispatch(Key::down), "Select Dual Button");
    using namespace std::chrono_literals;
    const EnvTime now{10s};
    check(app.dispatch(Key::enter, now) && app.dispatch(Key::enter, now) && app.wait_ms(now) == -1 &&
          app.dispatch(Key::enter, now) && app.wait_ms(now) == 100 && !app.tick(now + 99ms) &&
          app.tick(now + 100ms), "Shared application timer services held Dual Button only");
    check(app.dispatch(Key::back, now + 120ms) && !app.unit_mock() && app.wait_ms(now + 1s) == -1 &&
          !app.tick(now + 1s), "Leaving Dual Button cancels all simulated activity");
}
}

int main()
{
    joystick();
    scroll();
    step16();
    bytebutton();
    dual_button();
    unit_rgb();
    lifecycle();
}

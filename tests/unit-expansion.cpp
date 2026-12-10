#include "app.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using namespace zml;

void check(bool value, const char* message)
{
    if (value) return;
    std::cerr << message << '\n';
    std::exit(1);
}

void pahub()
{
    check(decode_pahub_mask({{0x3f}, 1}) == 0x3f && !decode_pahub_mask({{0x40}, 1}) &&
          !decode_pahub_mask({{}, 0}) && !decode_pahub_mask({{}, 2}), "PaHub exposed control bits and exact reply size");
    check(pahub_change_channel(0x20, 0, true) == 0x21 && pahub_change_channel(0x21, 5, false) == 1 &&
          !pahub_change_channel(0, 6, true) && !pahub_change_channel(64, 0, false), "PaHub independent bits and limits");
    PaHubMock mock;
    check(mock.mask() == 0 && mock.handle(0, -1, false) && mock.channel() == 5 && mock.handle(0, 0, true) &&
          mock.handle(0, 1, false) && mock.handle(0, 0, true) && mock.mask() == 33, "PaHub enables multiple fixture ports");
    check(mock.handle(2, 0, true) && !mock.mask() && !mock.handle(1, 0, true) && !mock.handle(0, 0, true) &&
          mock.handle(2, 0, true) && mock.mask() == 33 && mock.handle(1, 0, true) && mock.mask() == 0,
          "PaHub aborts writes while offline and supports all-off after recovery");
}

void extio()
{
    for (unsigned ch = 0; ch < ext_channels; ++ch) {
        for (unsigned mode = 0; mode < ext_modes.size(); ++mode) {
            const auto cmd = ext_mode_write(ch, static_cast<ExtMode>(mode));
            check(cmd && cmd->reg == ch && cmd->payload.size == 1 && cmd->payload.bytes[0] == mode, "EXT mode bytes");
        }
        const auto rgb = ext_output_write(ch, ExtMode::rgb, 0x12ab34);
        check(rgb && rgb->reg == 0x70 + ch * 3 && rgb->payload.size == 3 &&
              rgb->payload.bytes == std::array<std::uint8_t, 4>{0x12, 0xab, 0x34, 0}, "EXT aligned RGB triplets");
        check(ext_output_write(ch, ExtMode::pwm, 100)->reg == 0x90 + ch &&
              ext_output_write(ch, ExtMode::servo, 180)->reg == 0x50 + ch &&
              ext_output_write(ch, ExtMode::output, 1)->reg == 0x10 + ch, "EXT valid channel and mode write map");
    }
    check(!ext_mode_write(8, ExtMode::input) && !ext_mode_write(0, static_cast<ExtMode>(6)) &&
          !ext_output_write(8, ExtMode::output, 0) && !ext_output_write(0, ExtMode::output, 2) &&
          !ext_output_write(0, ExtMode::pwm, 101) && !ext_output_write(0, ExtMode::servo, 181) &&
          !ext_output_write(0, ExtMode::rgb, 0x1000000) && !ext_output_write(0, ExtMode::adc, 1), "EXT rejects invalid writes");
    check(decode_ext_input(ExtMode::adc, {{0xff, 0x0f}, 2}) == 4095 &&
          decode_ext_input(ExtMode::adc, {{0x12, 0x01}, 2}) == 0x112 &&
          !decode_ext_input(ExtMode::adc, {{0, 0x10}, 2}) && !decode_ext_input(ExtMode::adc, {{}, 1}) &&
          !decode_ext_input(ExtMode::input, {{2}, 1}), "EXT bounds and LE decoding");
    ExtIoMock mock;
    check(mock.input(0) == 0 && mock.handle(2, 1, false) && mock.input(0) == 1 && mock.input(1) == 0 &&
          !mock.input(8) && mock.handle(3, 0, true) && mock.result() == ExtIoMock::Result::invalid,
          "EXT digital stimulus independent and input rejects output action");
    check(mock.handle(0, -1, false) && mock.selected() == 7 && mock.handle(1, 1, false) &&
          mock.channel().mode == ExtMode::input && mock.handle(1, 0, true) && mock.channel().mode == ExtMode::output &&
          mock.handle(3, 1, false) && !mock.channel().applied && mock.handle(3, 0, true) && mock.channel().applied == 1,
          "EXT mode and output have explicit independent apply steps");
    check(mock.handle(4, 0, true) && !mock.input(0) && !mock.handle(1, 0, true) && !mock.handle(3, 0, true) &&
          mock.handle(4, 0, true) && mock.channel().applied == 1 && mock.input(0) == 1,
          "EXT link fault suppresses all readings and writes until recovered");
    check(mock.handle(1, 1, false) && mock.handle(1, 0, true) && !mock.channel().applied && mock.input(7) == 0,
          "EXT mode change clears only the selected output and enables ADC");
    for (int i = 0; i < 17; ++i) mock.handle(2, 1, false);
    check(mock.input(7) == 4095 && mock.input(0) == 1, "EXT ADC clamps independently at 12-bit maximum");
    ExtIoMock outputs;
    check(outputs.handle(1, -1, false) && outputs.handle(1, 0, true) && outputs.channel().mode == ExtMode::pwm,
          "EXT PWM mode activation is explicit");
    for (unsigned i = 0; i < 105; ++i) outputs.handle(3, 1, false);
    check(outputs.channel().draft == 100 && !outputs.channel().applied && outputs.handle(3, 0, true) &&
          outputs.channel().applied == 100 && outputs.handle(0, 1, false) && !outputs.channel().applied,
          "EXT PWM clamps the draft at 100 and applies only to its own channel");
    for (unsigned i = 0; i < 3; ++i) outputs.handle(1, 1, false);
    check(outputs.handle(1, 0, true) && outputs.channel().mode == ExtMode::servo && outputs.handle(3, 1, false) &&
          outputs.handle(3, 0, true) && outputs.channel().applied == 1, "EXT Servo applies a documented angle");
    check(outputs.handle(1, 1, false) && outputs.handle(1, 0, true) && outputs.channel().mode == ExtMode::rgb &&
          outputs.handle(3, 1, false) && outputs.handle(3, 0, true) && outputs.channel().applied == 0xff0000 &&
          outputs.channels()[0].applied == 100, "EXT NeoPixel preset stays separate from applied PWM");
}
void signals()
{
    using namespace std::chrono_literals;
    const UnitTime now{1s};
    FlashLightMock flash;
    check(!flash.wakeup() && flash.handle(1, 0, true, now) && flash.light() == LightState::torch &&
          flash.requested_on() && !flash.advance(now + 2s), "Torch is steady without a timeout");
    check(!flash.handle(0, 1, false, now) && flash.handle(2, 0, true, now) && !flash.requested_on() &&
          flash.handle(0, 1, false, now) && flash.mode() == FlashMode::flash &&
          flash.handle(1, 0, true, now) && flash.light() == LightState::flash && flash.wakeup() == now + 220ms,
          "Flash selection and typical timeout are separate from an explicit EN request");
    check(!flash.advance(now + 219ms) && flash.advance(now + 220ms) && flash.light() == LightState::reduced &&
          flash.requested_on() && !flash.wakeup(), "Timeout reduces preview without deasserting EN");
    check(flash.handle(2, 0, true, now + 221ms) && flash.light() == LightState::off && !flash.requested_on() &&
          flash.handle(1, 0, true, now + 222ms) && flash.handle(2, 0, true, now + 223ms) &&
          !flash.advance(now + 1s), "Explicit off cancels the pending deadline");

    const auto valid = make_ir_fixture(IrFixture::valid);
    const auto data = decode_ir_nec(valid);
    check(valid.size == 67 && valid.microseconds[0] == 8960 && valid.microseconds[1] == 4480 && data &&
          data->address == 0xa6 && data->command == 0x53, "Standard NEC fixture length, timing and LSB-first decode");
    for (const auto fault : {IrFixture::bad_timing, IrFixture::bad_inverse, IrFixture::truncated}) {
        check(!decode_ir_nec(make_ir_fixture(fault)), "NEC rejects timing, inverse and truncated fixtures");
    }
    auto oversized = valid;
    ++oversized.size;
    check(!decode_ir_nec(oversized), "NEC rejects an oversized envelope");
    InfraredMock ir;
    check(!ir.transmit() && ir.handle(0, 1, false) && ir.transmit() && ir.handle(2, 0, true) &&
          ir.status() == InfraredMock::Status::tx_preview && !ir.decoded(), "TX previews without claiming RX");
    check(ir.handle(0, -1, false) && ir.handle(1, 1, false) && ir.handle(2, 0, true) &&
          ir.status() == InfraredMock::Status::rejected && ir.handle(3, 0, true) && !ir.frame().size &&
          ir.fixture() == 1 && ir.handle(4, 0, true) && ir.fixture() == 0 && ir.handle(2, 0, true) &&
          ir.status() == InfraredMock::Status::decoded, "RX rejects malformed capture, clears and recovers after reset");
}

void flash_lifecycle()
{
    using namespace std::chrono_literals;
    const EnvTime now{1s};
    App app({});
    check(app.dispatch(Key::one), "Open mock catalog");
    while (modules[app.module_index()].type != ModuleType::flashlight) check(app.dispatch(Key::down), "Find flashlight");
    check(app.dispatch(Key::enter, now) && !app.unit_mock() && app.wait_ms(now) == -1 &&
          app.dispatch(Key::enter, now) && app.wait_ms(now) == -1, "Details and idle mock start no timer");
    check(app.dispatch(Key::right, now) && app.dispatch(Key::down, now) && app.dispatch(Key::enter, now) &&
          app.wait_ms(now) == 220 && app.dispatch(Key::backspace, now) && !app.unit_mock() &&
          app.wait_ms(now) == -1 && !app.tick(now + 1s), "Leaving flash mock cancels its one-shot deadline");
}
void lora()
{
    using namespace std::chrono_literals;
    const UnitTime now{10s};
    LoraMock mock;
    check(!mock.wakeup() && !mock.gnss() && !mock.packet() && mock.bandwidth() == 125 &&
          !mock.handle(1, -1, false, now), "LoRa starts idle at a bounded profile without a synthetic fix");
    check(mock.handle(0, -1, false, now) && mock.bandwidth() == 500, "Wrap only through listed bandwidths");
    for (int i = 7; i < 12; ++i) check(mock.handle(1, 1, false, now), "Increase simulated SF");
    check(mock.spreading_factor() == 12 && !mock.handle(1, 1, false, now), "Clamp SF at supported subset limits");
    check(mock.handle(3, 0, true, now) && mock.radio() == LoraMock::Radio::tx_pending && !mock.handle(4, 0, true, now) &&
          !mock.handle(0, 1, false, now) && mock.handle(5, 1, false, now) && mock.gnss()->satellites == 8 &&
          mock.gnss()->longitude == "-45.6789" && !mock.advance(now + 249ms) && mock.advance(now + 250ms) &&
          mock.counters().tx == 1 && !mock.wakeup(), "TX timing does not control synthetic GNSS");
    check(mock.handle(4, 0, true, now + 1s) && mock.advance(now + 1250ms) && mock.packet() &&
          mock.packet()->rssi == -83 && mock.packet()->snr == 7 && mock.counters().rx == 1, "RX exposes one synthetic packet");
    check(mock.handle(2, 1, false, now + 2s) && mock.handle(4, 0, true, now + 2s) && !mock.packet() &&
          !mock.advance(now + 2999ms) && mock.advance(now + 3s) && mock.counters().timeouts == 1 &&
          mock.radio() == LoraMock::Radio::timeout, "Timeout is distinct, bounded and clears stale metrics");
    check(mock.handle(2, 1, false, now + 4s) && mock.handle(4, 0, true, now + 4s) &&
          mock.advance(now + 4250ms) && mock.counters().errors == 1 && !mock.packet() &&
          mock.radio() == LoraMock::Radio::rx_error && mock.handle(2, 1, false, now + 5s) &&
          mock.handle(4, 0, true, now + 5s) && mock.advance(now + 5250ms) && mock.counters().rx == 2,
          "RX error does not create packets and a subsequent clean receive works");
    check(mock.handle(4, 0, true, now + 6s) && mock.handle(6, 0, true, now + 6s) && !mock.gnss() && !mock.packet() &&
          !mock.advance(now + 7s) && mock.counters().rx == 0, "Reset cancels RX and clears bounded state");
}

void radio_lifecycle()
{
    using namespace std::chrono_literals;
    const EnvTime now{1s};
    App app({});
    check(app.dispatch(Key::one), "Open mock catalog");
    while (modules[app.module_index()].type != ModuleType::lora) check(app.dispatch(Key::down), "Find LoRa cap");
    check(app.dispatch(Key::enter, now) && app.dispatch(Key::enter, now) && app.wait_ms(now) == -1, "LoRa idle has no timer");
    for (int i = 0; i < 4; ++i) check(app.dispatch(Key::down, now), "Focus receive action");
    check(app.dispatch(Key::enter, now) && app.wait_ms(now) == 250 && app.dispatch(Key::back, now) &&
          !app.unit_mock() && app.wait_ms(now) == -1 && !app.tick(now + 1s), "Leaving LoRa cancels pending mock RX");
}
} // namespace

int main()
{
    pahub();
    extio();
    signals();
    flash_lifecycle();
    lora();
    radio_lifecycle();
}

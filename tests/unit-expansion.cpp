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
}
} // namespace

int main()
{
    pahub();
    extio();
}

#include "unit-mock.hpp"

#include <algorithm>

namespace zml {
namespace {
constexpr unsigned exposed_ports = (1U << pahub_channels) - 1;
// Unit EXT.IO2 firmware V3, U011-B. No system registers or physical transport.
constexpr unsigned mode_reg = 0x00, digital_out = 0x10, digital_in = 0x20, adc12 = 0x40,
                   servo_reg = 0x50, rgb_reg = 0x70, pwm_reg = 0x90;
std::uint8_t octet(unsigned n) { return static_cast<std::uint8_t>(n); }
unsigned wrap(unsigned current, int direction, unsigned count)
{
    return (current + count + direction) % count;
}
}

std::optional<std::uint8_t> decode_pahub_mask(UnitReply reply)
{
    if (reply.size != 1 || reply.bytes[0] > exposed_ports) return {};
    return reply.bytes[0];
}

std::optional<std::uint8_t> pahub_change_channel(unsigned mask, unsigned channel, bool enabled)
{
    if (mask > exposed_ports || channel >= pahub_channels) return {};
    const auto bit = 1U << channel;
    return octet(enabled ? mask | bit : mask & ~bit);
}

std::optional<std::uint8_t> PaHubMock::mask() const
{
    return decode_pahub_mask({{control_}, online_ ? 1U : 0U});
}

bool PaHubMock::apply(std::uint8_t control)
{
    if (!online_ || !decode_pahub_mask({{control}, 1})) return false;
    control_ = control;
    return true;
}

bool PaHubMock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) channel_ = wrap(channel_, direction, pahub_channels);
    else if (row == 0 && enter) {
        const auto current = mask();
        if (!current) return false;
        return apply(*pahub_change_channel(*current, channel_, !(*current & (1U << channel_))));
    } else if (row == 1 && enter) return apply(0);
    else if (row == 2 && enter) online_ = !online_;
    else return false;
    return true;
}

std::optional<UnitWrite> ext_mode_write(unsigned channel, ExtMode mode)
{
    if (channel >= ext_channels || static_cast<unsigned>(mode) >= ext_modes.size()) return {};
    return UnitWrite{octet(mode_reg + channel), {{static_cast<std::uint8_t>(mode)}, 1}};
}

std::optional<UnitWrite> ext_output_write(unsigned ch, ExtMode mode, unsigned n)
{
    if (ch >= ext_channels) return {};
    switch (mode) {
    case ExtMode::output:
        if (n <= 1) return UnitWrite{octet(digital_out + ch), {{octet(n)}, 1}};
        break;
    case ExtMode::servo:
        if (n <= 180) return UnitWrite{octet(servo_reg + ch), {{octet(n)}, 1}};
        break;
    case ExtMode::rgb:
        if (n <= 0xffffff) return UnitWrite{octet(rgb_reg + 3 * ch), {{octet(n >> 16), octet(n >> 8), octet(n)}, 3}};
        break;
    case ExtMode::pwm:
        if (n <= 100) return UnitWrite{octet(pwm_reg + ch), {{octet(n)}, 1}};
        break;
    default: break;
    }
    return {};
}

std::optional<unsigned> decode_ext_input(ExtMode mode, UnitReply reply)
{
    if (mode == ExtMode::input && reply.size == 1 && reply.bytes[0] <= 1) return reply.bytes[0];
    if (mode == ExtMode::adc && reply.size == 2 && reply.bytes[1] < 16) {
        return reply.bytes[0] | (static_cast<unsigned>(reply.bytes[1]) << 8);
    }
    return {};
}

UnitReply ExtIoMock::reply(unsigned reg) const
{
    if (!online_) return {};
    if (reg >= digital_in && reg < digital_in + ext_channels) {
        const auto& ch = channels_[reg - digital_in];
        if (ch.mode == ExtMode::input) return {{octet(ch.stimulus)}, 1};
    }
    if (reg >= adc12 && reg < adc12 + 2 * ext_channels && (reg - adc12) % 2 == 0) {
        const auto& ch = channels_[(reg - adc12) / 2];
        if (ch.mode == ExtMode::adc) return {{octet(ch.stimulus), octet(ch.stimulus >> 8)}, 2};
    }
    return {};
}

std::optional<unsigned> ExtIoMock::input(unsigned index) const
{
    if (index >= ext_channels) return {};
    const auto mode = channels_[index].mode;
    return decode_ext_input(mode, reply(mode == ExtMode::adc ? adc12 + 2 * index : digital_in + index));
}

bool ExtIoMock::apply(UnitWrite command)
{
    if (!online_) return false;
    const auto& data = command.payload;
    const unsigned reg = command.reg;
    auto& ch = channels_[selected_];
    if (reg == mode_reg + selected_ && data.size == 1 && data.bytes[0] < ext_modes.size()) {
        const auto mode = static_cast<ExtMode>(data.bytes[0]);
        if (mode != ch.mode) ch = {mode, mode, 0, 0, std::nullopt};
        return true;
    }
    // The fixture only accepts the current channel's register and mode.
    const unsigned n = data.size == 3 ? (static_cast<unsigned>(data.bytes[0]) << 16) |
                                       (static_cast<unsigned>(data.bytes[1]) << 8) | data.bytes[2] : data.bytes[0];
    const auto expected = ext_output_write(selected_, ch.mode, n);
    if (!expected || expected->reg != reg || expected->payload.size != data.size) return false;
    ch.applied = n;
    return true;
}

bool ExtIoMock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) {
        selected_ = wrap(selected_, direction, ext_channels);
        result_ = Result::ready;
        return true;
    }
    if (row == 4 && enter) {
        online_ = !online_;
        result_ = Result::ready;
        return true;
    }
    if (!online_) return false;
    auto& ch = channels_[selected_];
    if (row == 1 && direction) {
        ch.draft_mode = static_cast<ExtMode>(wrap(static_cast<unsigned>(ch.draft_mode), direction, ext_modes.size()));
        result_ = Result::ready;
    } else if (row == 1 && enter) {
        result_ = apply(*ext_mode_write(selected_, ch.draft_mode)) ? Result::applied : Result::invalid;
    } else if (row == 2 && direction && (ch.mode == ExtMode::input || ch.mode == ExtMode::adc)) {
        ch.stimulus = ch.mode == ExtMode::input ? 1U - ch.stimulus :
                      static_cast<unsigned>(std::clamp(static_cast<int>(ch.stimulus) + direction * 256, 0, 4095));
        result_ = Result::ready;
    } else if (row == 3 && direction && ch.mode >= ExtMode::output && ch.mode != ExtMode::adc) {
        if (ch.mode == ExtMode::output) ch.draft = 1U - ch.draft;
        else if (ch.mode == ExtMode::rgb) ch.draft = wrap(ch.draft, direction, unit_presets.size());
        else ch.draft = static_cast<unsigned>(std::clamp(static_cast<int>(ch.draft) + direction,
                                                        0, ch.mode == ExtMode::servo ? 180 : 100));
        result_ = Result::ready;
    } else if ((row == 2 || row == 3) && (direction || enter)) {
        const auto write = row == 3 && enter ? ext_output_write(selected_, ch.mode,
            ch.mode == ExtMode::rgb ? unit_presets[ch.draft].color : ch.draft) : std::nullopt;
        result_ = write && apply(*write) ? Result::applied : Result::invalid;
    } else return false;
    return true;
}

} // namespace zml

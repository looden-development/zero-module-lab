#pragma once

#include "unit-mock-types.hpp"

#include <optional>
#include <string_view>

namespace zml {

// PCA9548AP control byte; only the six downstream ports exposed on U040-B-V21.
inline constexpr int pahub_channels = 6;
std::optional<std::uint8_t> decode_pahub_mask(UnitReply reply);
std::optional<std::uint8_t> pahub_change_channel(unsigned mask, unsigned channel, bool enabled);

struct PaHubMask { std::uint8_t bits; };
struct PaHubMock {
    PaHubMock() = default;
    explicit PaHubMock(PaHubMask mask) : control_(mask.bits) {}
    static constexpr int fields = 3;
    bool handle(int row, int direction, bool enter);
    unsigned channel() const { return channel_; }
    bool online() const { return online_; }
    std::optional<std::uint8_t> mask() const;

private:
    bool apply(std::uint8_t control);
    unsigned channel_ = 0;
    std::uint8_t control_ = 0;
    bool online_ = true;
};

enum class ExtMode : std::uint8_t { input, output, adc, servo, rgb, pwm };
inline constexpr std::array<std::string_view, 6> ext_modes{"Input", "Output", "ADC", "Servo", "RGB", "PWM"};
inline constexpr unsigned ext_channels = 8;
std::optional<UnitWrite> ext_mode_write(unsigned channel, ExtMode mode);
std::optional<UnitWrite> ext_output_write(unsigned channel, ExtMode mode, unsigned value);
std::optional<unsigned> decode_ext_input(ExtMode mode, UnitReply reply);

struct ExtIoMock {
    ExtIoMock() = default;
    explicit ExtIoMock(ExtMode mode)
    {
        for (auto& ch : channels_) ch.mode = ch.draft_mode = mode;
    }
    static constexpr int fields = 5;
    struct Channel {
        ExtMode mode = ExtMode::input, draft_mode = ExtMode::input;
        unsigned stimulus = 0, draft = 0;
        std::optional<unsigned> applied;
    };
    enum class Result { ready, applied, invalid };
    bool handle(int row, int direction, bool enter);
    unsigned selected() const { return selected_; }
    const auto& channels() const { return channels_; }
    const Channel& channel() const { return channels_[selected_]; }
    bool online() const { return online_; }
    Result result() const { return result_; }
    std::optional<unsigned> input(unsigned channel) const;

private:
    bool apply(UnitWrite command);
    UnitReply reply(unsigned reg) const;
    std::array<Channel, ext_channels> channels_{};
    unsigned selected_ = 0;
    bool online_ = true;
    Result result_ = Result::ready;
};

} // namespace zml

#pragma once

#include "unit-mock-types.hpp"

#include <optional>
#include <string_view>

namespace zml {

enum class FlashMode { torch, flash };
enum class LightState { off, torch, flash, reduced };
struct FlashLightMock {
    FlashLightMock() = default;
    explicit FlashLightMock(FlashMode mode) : mode_(mode) {}
    static constexpr int fields = 3;
    static constexpr auto typical_flash = std::chrono::milliseconds(220);
    bool handle(int row, int direction, bool enter, UnitTime now);
    bool advance(UnitTime now);
    std::optional<UnitTime> wakeup() const { return due_; }
    FlashMode mode() const { return mode_; }
    bool requested_on() const { return requested_; }
    LightState light() const { return light_; }

private:
    FlashMode mode_ = FlashMode::torch;
    bool requested_ = false;
    LightState light_ = LightState::off;
    std::optional<UnitTime> due_;
};

// One synthetic envelope: header, 32 mark/space pairs and trailing mark.
struct IrFrame {
    std::array<std::uint16_t, 67> microseconds{};
    unsigned size = 0;
};
struct IrMessage { std::uint8_t address, command; };
enum class IrFixture { valid, bad_timing, bad_inverse, truncated };
IrFrame make_ir_fixture(IrFixture fixture);
std::optional<IrMessage> decode_ir_nec(const IrFrame& frame);

struct InfraredMock {
    static constexpr int fields = 5;
    static constexpr std::array<std::string_view, 4> fixtures{"Valid NEC", "Bad timing", "Bad inverse", "Truncated"};
    enum class Status { ready, tx_preview, decoded, rejected };
    bool handle(int row, int direction, bool enter);
    bool transmit() const { return transmit_; }
    unsigned fixture() const { return fixture_; }
    Status status() const { return status_; }
    const IrFrame& frame() const { return frame_; }
    std::optional<IrMessage> decoded() const { return decoded_; }

private:
    void clear();
    bool transmit_ = false;
    unsigned fixture_ = 0;
    Status status_ = Status::ready;
    IrFrame frame_;
    std::optional<IrMessage> decoded_;
};

} // namespace zml

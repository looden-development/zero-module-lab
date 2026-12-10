#include "unit-signal-mocks.hpp"

namespace zml {

bool FlashLightMock::handle(int row, int direction, bool enter, UnitTime now)
{
    if (row == 0 && direction && !requested_) {
        mode_ = mode_ == FlashMode::torch ? FlashMode::flash : FlashMode::torch;
    } else if (row == 1 && enter && !requested_) {
        requested_ = true;
        light_ = mode_ == FlashMode::flash ? LightState::flash : LightState::torch;
        if (light_ == LightState::flash) due_ = now + typical_flash;
    } else if (row == 2 && enter && requested_) {
        requested_ = false;
        light_ = LightState::off;
        due_.reset();
    } else return false;
    return true;
}

bool FlashLightMock::advance(UnitTime now)
{
    if (!due_ || now < *due_) return false;
    // AW3641E flash timeout lowers current while EN stays asserted, not off.
    light_ = LightState::reduced;
    due_.reset();
    return true;
}

namespace {
constexpr unsigned nec_unit = 560;
bool near(unsigned value, unsigned nominal)
{
    // The tolerances are for synthetic software envelopes, not a sensor spec.
    return value * 4 >= nominal * 3 && value * 4 <= nominal * 5;
}
}

IrFrame make_ir_fixture(IrFixture fixture)
{
    IrFrame result;
    result.size = result.microseconds.size();
    auto& p = result.microseconds;
    p[0] = 16 * nec_unit;
    p[1] = 8 * nec_unit;
    // Arbitrary software test bytes, not a device-control database.
    const std::array<unsigned, 4> data{0xa6, 0x59, 0x53, fixture == IrFixture::bad_inverse ? 0x2cU : 0xacU};
    for (unsigned bit = 0; bit < 32; ++bit) {
        p[2 + 2 * bit] = nec_unit;
        p[3 + 2 * bit] = data[bit / 8] & (1U << (bit % 8)) ? 3 * nec_unit : nec_unit;
    }
    p[66] = nec_unit;
    if (fixture == IrFixture::bad_timing) p[7] = 6 * nec_unit;
    if (fixture == IrFixture::truncated) result.size = 19;
    return result;
}

std::optional<IrMessage> decode_ir_nec(const IrFrame& frame)
{
    const auto& p = frame.microseconds;
    if (frame.size != p.size() || !near(p[0], 16 * nec_unit) || !near(p[1], 8 * nec_unit) ||
        !near(p[66], nec_unit)) return {};
    std::array<std::uint8_t, 4> data{};
    for (unsigned bit = 0; bit < 32; ++bit) {
        if (!near(p[2 + 2 * bit], nec_unit)) return {};
        const auto space = p[3 + 2 * bit];
        if (near(space, 3 * nec_unit)) data[bit / 8] |= 1U << (bit % 8);
        else if (!near(space, nec_unit)) return {};
    }
    if ((data[0] ^ data[1]) != 0xff || (data[2] ^ data[3]) != 0xff) return {};
    return IrMessage{data[0], data[2]};
}

void InfraredMock::clear()
{
    status_ = Status::ready;
    frame_ = {};
    decoded_.reset();
}

bool InfraredMock::handle(int row, int direction, bool enter)
{
    if (row == 0 && direction) {
        transmit_ = !transmit_;
        clear();
    } else if (row == 1 && direction) {
        fixture_ = (fixture_ + fixtures.size() + direction) % fixtures.size();
        clear();
    } else if (row == 2 && enter) {
        frame_ = make_ir_fixture(static_cast<IrFixture>(fixture_));
        decoded_ = transmit_ ? std::nullopt : decode_ir_nec(frame_);
        status_ = transmit_ ? Status::tx_preview : decoded_ ? Status::decoded : Status::rejected;
    } else if (row == 3 && enter) clear();
    else if (row == 4 && enter) *this = {};
    else return false;
    return true;
}

} // namespace zml

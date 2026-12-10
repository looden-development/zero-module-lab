#pragma once

#include <array>
#include <chrono>
#include <cstdint>

namespace zml {

using UnitTime = std::chrono::steady_clock::time_point;

// A bounded simulated I2C reply. No filesystem, device handle or bus backend.
struct UnitReply {
    std::array<std::uint8_t, 4> bytes{};
    unsigned size = 0;
};

struct UnitWrite { std::uint8_t reg; UnitReply payload; };

} // namespace zml

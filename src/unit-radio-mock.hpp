#pragma once

#include "unit-mock-types.hpp"

#include <optional>
#include <string_view>

namespace zml {

struct LoraBandwidth { unsigned khz; };
struct LoraMock {
    LoraMock() = default;
    explicit LoraMock(LoraBandwidth bandwidth);
    static constexpr int fields = 7;
    static constexpr std::array<unsigned, 3> bandwidths{125, 250, 500};
    static constexpr std::array<std::string_view, 3> rx_fixtures{"Packet", "Timeout", "RX error"};
    enum class Radio { idle, tx_pending, rx_pending, tx_done, rx_done, timeout, rx_error };
    struct Counters { unsigned tx = 0, rx = 0, timeouts = 0, errors = 0; };
    struct Packet { std::string_view text; int rssi, snr; };
    struct Fix { std::string_view latitude, longitude; unsigned satellites; };

    bool handle(int row, int direction, bool enter, UnitTime now);
    bool advance(UnitTime now);
    std::optional<UnitTime> wakeup() const { return due_; }
    Radio radio() const { return radio_; }
    unsigned bandwidth() const { return bandwidths[bw_]; }
    int spreading_factor() const { return sf_; }
    unsigned fixture() const { return fixture_; }
    const Counters& counters() const { return counters_; }
    std::optional<Packet> packet() const;
    std::optional<Fix> gnss() const;

private:
    Radio radio_ = Radio::idle;
    unsigned bw_ = 0, fixture_ = 0;
    int sf_ = 7;
    bool fix_ = false;
    Counters counters_;
    std::optional<UnitTime> due_;
};

} // namespace zml

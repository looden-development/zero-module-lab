#include "unit-radio-mock.hpp"

#include <algorithm>
#include <limits>

namespace zml {
namespace {
using namespace std::chrono_literals;
constexpr auto fixture_exchange = 250ms;
constexpr auto fixture_timeout = 1000ms;
void increment(unsigned& count)
{
    if (count < std::numeric_limits<unsigned>::max()) ++count;
}
}

LoraMock::LoraMock(LoraBandwidth bandwidth)
{
    const auto it = std::find(bandwidths.begin(), bandwidths.end(), bandwidth.khz);
    if (it != bandwidths.end()) bw_ = static_cast<unsigned>(it - bandwidths.begin());
}

std::optional<LoraMock::Packet> LoraMock::packet() const
{
    if (radio_ != Radio::rx_done) return {};
    return Packet{"ZML-RX 01", -83, 7};
}

std::optional<LoraMock::Fix> LoraMock::gnss() const
{
    if (!fix_) return {};
    // Deliberately fixed coordinates, unrelated to the host or any receiver.
    return Fix{"+12.3456", "-45.6789", 8};
}

bool LoraMock::handle(int row, int direction, bool enter, UnitTime now)
{
    if (row == 5 && (direction || enter)) {
        fix_ = !fix_;
        return true;
    }
    if (row == 6 && enter) {
        *this = {};
        return true;
    }
    if (due_) return false;
    if (row == 0 && direction) {
        bw_ = (bw_ + bandwidths.size() + direction) % bandwidths.size();
    } else if (row == 1 && direction) {
        const int next = std::clamp(sf_ + direction, 7, 12);
        if (next == sf_) return false;
        sf_ = next;
    } else if (row == 2 && direction) {
        fixture_ = (fixture_ + rx_fixtures.size() + direction) % rx_fixtures.size();
    } else if (row == 3 && enter) {
        radio_ = Radio::tx_pending;
        due_ = now + fixture_exchange;
    } else if (row == 4 && enter) {
        radio_ = Radio::rx_pending;
        due_ = now + (fixture_ == 1 ? fixture_timeout : fixture_exchange);
    } else return false;
    return true;
}

bool LoraMock::advance(UnitTime now)
{
    if (!due_ || now < *due_) return false;
    due_.reset();
    if (radio_ == Radio::tx_pending) {
        radio_ = Radio::tx_done;
        increment(counters_.tx);
    } else if (fixture_ == 1) {
        radio_ = Radio::timeout;
        increment(counters_.timeouts);
    } else if (fixture_ == 2) {
        radio_ = Radio::rx_error;
        increment(counters_.errors);
    } else {
        radio_ = Radio::rx_done;
        increment(counters_.rx);
    }
    return true;
}

} // namespace zml

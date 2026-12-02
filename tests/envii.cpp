#include "envii.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

using namespace zml;
using namespace std::chrono_literals;
constexpr EnvTime start{10s};

void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct Transaction {
    EnvTime at;
    std::uint8_t address;
    std::vector<std::uint8_t> bytes;
    std::size_t read_size = 0;

    bool operator==(const Transaction& other) const
    {
        return at == other.at && address == other.address && bytes == other.bytes &&
               read_size == other.read_size;
    }
};

struct Trace final : EnvTransport {
    std::vector<Transaction> transactions;
    MockEnvTransport mock;
    std::uint8_t bmp_register = 0;
    std::size_t bmp_trigger_count = 0;
    std::size_t busy_polls = 0;
    bool corrupt_sht_status = false;
    bool corrupt_sht_sample = false;
    bool short_sht_sample = false;
    bool heater_on = false;
    bool bad_id = false;
    bool blank_trim = false;
    bool zero_p1 = false;
    bool skipped_temperature = false;
    bool skipped_pressure = false;
    bool normal_mode = false;
    bool filter_on = false;

    bool write(std::uint8_t address, std::initializer_list<std::uint8_t> bytes,
               EnvTime now) override
    {
        transactions.push_back({now, address, bytes});
        if (address == 0x76) {
            if (bytes.size() == 1) {
                bmp_register = *bytes.begin();
            } else if (bytes.size() == 2 && bytes.begin()[0] == 0xf4) {
                ++bmp_trigger_count;
            }
        }
        return mock.write(address, bytes, now);
    }

    std::size_t read(std::uint8_t address, std::uint8_t* bytes, std::size_t size,
                     EnvTime now) override
    {
        transactions.push_back({now, address, {}, size});
        const auto count = mock.read(address, bytes, size, now);
        if (count != size) {
            return count;
        }
        if (address == 0x44) {
            if (size == 3 && heater_on) {
                bytes[0] |= 0x20;
                bytes[2] = sht30_crc(bytes[0], bytes[1]);
            }
            if ((size == 3 && corrupt_sht_status) || (size == 6 && corrupt_sht_sample)) {
                bytes[size - 1] ^= 0x01;
            }
            return size == 6 && short_sht_sample ? size - 1 : size;
        }
        switch (bmp_register) {
        case 0xd0: if (bad_id) bytes[0] = 0x60; break;
        case 0xf3:
            if (bmp_trigger_count && busy_polls) {
                --busy_polls;
                bytes[0] = 0x08;
            }
            break;
        case 0xf4: if (normal_mode) bytes[0] = 0x27; break;
        case 0xf5: if (filter_on) bytes[0] = 0x04; break;
        case 0x88:
            if (blank_trim) std::fill_n(bytes, size, 0xff);
            if (zero_p1) bytes[6] = bytes[7] = 0;
            break;
        case 0xf7:
            if (skipped_pressure) { bytes[0] = 0x80; bytes[1] = bytes[2] = 0; }
            if (skipped_temperature) { bytes[3] = 0x80; bytes[4] = bytes[5] = 0; }
            break;
        }
        return size;
    }
};

void through(EnvSession& session, EnvTime now)
{
    auto next = session.wakeup();
    while (next && *next <= now) {
        const auto due = *next;
        session.advance(due);
        next = session.wakeup();
        check(!next || *next > due, "Each deadline advances or clears");
    }
    session.advance(now);
}

void start_mock(EnvSession& session)
{
    session.select(EnvRoute::mock);
    check(session.state() == EnvState::ready && !session.wakeup(), "Selection is idle");
    check(session.toggle(start), "Explicit mock start");
}

void protocol()
{
    check(sht30_crc(0xbe, 0xef) == 0x92, "Sensirion CRC reference BEEF -> 92");
    Trace trace;
    EnvSession session(trace);
    start_mock(session);
    check(trace.transactions.empty(), "Selection and activation only schedule work");
    through(session, start + 21ms);
    const std::vector<Transaction> expected{
        {start, 0x44, {0xf3, 0x2d}}, {start, 0x76, {0xd0}}, {start, 0x76, {}, 1},
        {start, 0x76, {0xf3}}, {start, 0x76, {}, 1}, {start, 0x76, {0xf4}}, {start, 0x76, {}, 1},
        {start, 0x76, {0xf5}}, {start, 0x76, {}, 1}, {start, 0x76, {0x88}}, {start, 0x76, {}, 24},
        {start, 0x76, {0xf4, 0x25}},
        {start + 1ms, 0x44, {}, 3}, {start + 1ms, 0x44, {0x24, 0x00}},
        {start + 10ms, 0x76, {0xf3}}, {start + 10ms, 0x76, {}, 1},
        {start + 10ms, 0x76, {0xf7}}, {start + 10ms, 0x76, {}, 6},
        {start + 21ms, 0x44, {}, 6},
    };
    check(trace.transactions == expected, "Exact first-cycle transactions and deadlines");
    check(session.sht_health() == EnvHealth::ready && session.bmp_health() == EnvHealth::ready,
          "Both sensors independently ready");
    check(session.history().size() == 1 && session.history().front().at == start + 21ms,
          "Sample receives its actual monotonic timestamp");
    const auto& values = session.history().front().values;
    check(values[0] && std::abs(*values[0] - 24.16152) < 0.001 &&
          values[1] && std::abs(*values[1] - 45.01411) < 0.001, "SHT30 conversions");
    // Appendix §8.1 truncates t_fine to an integer, unlike the worked example's intermediate arithmetic.
    check(values[2] && std::abs(*values[2] - 1006.5327) < 0.0002,
          "Bosch §3.12 trim and ADC reference (100653.27 Pa)");

    trace.transactions.clear();
    through(session, start + 1s + 20ms);
    const auto second = start + 1s;
    const std::vector<Transaction> regular{
        {second, 0x44, {0x24, 0x00}}, {second, 0x76, {0xf4, 0x25}},
        {second + 10ms, 0x76, {0xf3}}, {second + 10ms, 0x76, {}, 1},
        {second + 10ms, 0x76, {0xf7}}, {second + 10ms, 0x76, {}, 6}, {second + 20ms, 0x44, {}, 6},
    };
    check(trace.transactions == regular, "Later samples use only the measurement allowlist");
}

void faults()
{
    for (const auto fault : {&Trace::corrupt_sht_status, &Trace::corrupt_sht_sample,
                             &Trace::short_sht_sample, &Trace::heater_on}) {
        Trace trace;
        trace.*fault = true;
        EnvSession session(trace);
        start_mock(session);
        through(session, start + 21ms);
        check(session.sht_health() == EnvHealth::error && session.bmp_health() == EnvHealth::ready,
              "SHT30 failure leaves BMP280 operational");
        const auto& values = session.history().back().values;
        check(!values[0] && !values[1] && values[2], "Discard the complete invalid SHT30 pair");
        trace.transactions.clear();
        through(session, start + 1020ms);
        check(std::none_of(trace.transactions.begin(), trace.transactions.end(),
                          [](const auto& entry) { return entry.address == 0x44; }),
              "No automatic retry of a failed SHT30");
    }
    for (const auto fault : {&Trace::bad_id, &Trace::blank_trim, &Trace::zero_p1,
                             &Trace::normal_mode, &Trace::filter_on,
                             &Trace::skipped_pressure, &Trace::skipped_temperature}) {
        Trace trace;
        trace.*fault = true;
        EnvSession session(trace);
        start_mock(session);
        through(session, start + 21ms);
        check(session.bmp_health() == EnvHealth::error && session.sht_health() == EnvHealth::ready,
              "BMP280 failure leaves SHT30 operational");
        check(static_cast<bool>(trace.bmp_trigger_count) ==
              (fault == &Trace::skipped_pressure || fault == &Trace::skipped_temperature),
              "BMP280 must pass identification and configuration before triggering");
        check(!session.range(EnvMetric::pressure) && !session.reading(EnvMetric::pressure).value,
              "Invalid pressure stays absent in display and graph");
    }
    for (std::size_t busy : {1, 2}) {
        Trace trace;
        trace.busy_polls = busy;
        EnvSession session(trace);
        start_mock(session);
        through(session, start + 21ms);
        check(session.bmp_health() == (busy == 1 ? EnvHealth::ready : EnvHealth::error),
              "BMP280 allows one additional busy-status check");
        check(trace.bmp_trigger_count == 1 && trace.busy_polls == 0, "Busy check never retriggers");
        const Transaction retry{start + 15ms, 0x76, {0xf3}};
        check(std::count(trace.transactions.begin(), trace.transactions.end(), retry) == 1,
              "Busy retry is exactly five milliseconds later");
    }
    Trace trace;
    trace.bad_id = trace.corrupt_sht_status = true;
    EnvSession session(trace);
    start_mock(session);
    through(session, start + 21ms);
    check(session.state() == EnvState::failed && !session.reading(EnvMetric::temperature).value,
          "Two failures stop sampling and suppress invalid values");
    const auto calls = trace.transactions.size();
    through(session, start + 30s);
    check(trace.transactions.size() == calls, "Combined failure stays stopped");
}

void lifecycle()
{
    Trace trace;
    EnvSession session(trace);
    for (const auto route : {EnvRoute::grove, EnvRoute::unknown, static_cast<EnvRoute>(-1)}) {
        session.select(route);
        check(session.state() == EnvState::blocked && !session.toggle(start) && !session.wakeup(),
              "Only the explicit mock route may activate");
        session.advance(start);
    }
    check(trace.transactions.empty(), "Denied routes never touch the transport");
    start_mock(session);
    through(session, start + 21ms);
    through(session, start + 1s + 10ms);
    check(session.toggle(start + 1s + 10ms) && session.state() == EnvState::paused,
          "Pause cancels the partially complete cycle");
    const auto calls = trace.transactions.size();
    through(session, start + 2s + 20ms);
    check(!session.reading(EnvMetric::temperature).stale, "Fresh until the two-second boundary");
    through(session, start + 2s + 21ms);
    check(trace.transactions.size() == calls && session.history().size() == 1 &&
          session.reading(EnvMetric::temperature).stale,
          "Canceled completion stays unpublished and old readings go stale");
    check(session.toggle(start + 3s), "Resume is explicit");
    through(session, start + 3s + 20ms);
    check(session.history().size() == 2 && !session.reading(EnvMetric::temperature).stale,
          "New sample restores freshness");
    check(!env_connects(session.history()[0], session.history()[1], EnvMetric::temperature),
          "Graph does not join samples across a pause");

    session.advance(start + 20s);
    check(session.history().size() == 2 && trace.bmp_trigger_count == 4,
          "A missed deadline starts one cycle and never catches up in a burst");
    session.advance(start + 22s);
    check(session.history().size() == 2 && trace.bmp_trigger_count == 5,
          "A conversion overtaken by the next interval is discarded without reading it as fresh");
    session.stop();
    const auto stopped = trace.transactions.size();
    session.advance(start + 23s);
    check(trace.transactions.size() == stopped && session.history().empty() && !session.wakeup(),
          "Stop clears history, work and late results");
}

void rolling_graph()
{
    MockEnvTransport mock;
    EnvSession session(mock);
    start_mock(session);
    through(session, start + 310s + 100ms);
    const auto& history = session.history();
    check(history.size() == 300 && history.front().at > session.now() - env_window &&
          session.window_start() == start + 10s + 100ms, "Keep only 300 samples inside the window");
    const auto range = session.range(EnvMetric::humidity);
    check(range && range->min < range->max && range->min > 0.0, "Extrema use valid values");
    const EnvSample missing{history[1].at, {}, false};
    check(env_connects(history[0], history[1], EnvMetric::humidity) &&
          !env_connects(history[0], missing, EnvMetric::humidity) &&
          !env_connects(missing, history[2], EnvMetric::humidity), "Do not interpolate missing samples");
    check(session.toggle(start + 310s + 100ms), "Pause the rolling graph");
    through(session, start + 611s);
    check(history.empty() && !session.range(EnvMetric::humidity), "Expired samples leave the graph and extrema");
}

} // namespace

int main()
{
    protocol();
    faults();
    lifecycle();
    rolling_graph();
}

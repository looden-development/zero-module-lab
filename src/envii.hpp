#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <optional>

namespace zml {

using EnvClock = std::chrono::steady_clock;
using EnvTime = EnvClock::time_point;
inline constexpr auto env_window = std::chrono::minutes(5);
inline constexpr std::size_t env_capacity = 300;

enum class EnvRoute { unknown, mock, grove };
enum class EnvState { ready, running, paused, failed, blocked };
enum class EnvHealth { unavailable, ready, error };
enum class EnvMetric { temperature, humidity, pressure };

using EnvValues = std::array<std::optional<double>, 3>;

struct EnvSample {
    EnvTime at;
    EnvValues values;
    bool gap_before;
};

struct EnvReading {
    std::optional<double> value;
    bool stale;
};

struct EnvRange { double min, max; };

bool env_connects(const EnvSample& before, const EnvSample& after, EnvMetric metric);
std::uint8_t sht30_crc(std::uint8_t high, std::uint8_t low);

class EnvTransport {
public:
    virtual ~EnvTransport() = default;
    virtual bool write(std::uint8_t address, std::initializer_list<std::uint8_t> bytes,
                       EnvTime now) = 0;
    virtual std::size_t read(std::uint8_t address, std::uint8_t* bytes, std::size_t size,
                             EnvTime now) = 0;
};

class MockEnvTransport final : public EnvTransport {
public:
    enum class Scenario { normal, bad_pressure_id };
    explicit MockEnvTransport(Scenario scenario = Scenario::normal) : scenario_(scenario) {}
    void reset() { *this = MockEnvTransport(scenario_); }

    bool write(std::uint8_t address, std::initializer_list<std::uint8_t> bytes,
               EnvTime now) override;
    std::size_t read(std::uint8_t address, std::uint8_t* bytes, std::size_t size,
                     EnvTime now) override;

private:
    enum class ShtReply { none, status, measurement };

    Scenario scenario_;
    ShtReply sht_reply_ = ShtReply::none;
    EnvTime sht_ready_{};
    unsigned sht_index_ = 0;
    std::optional<std::uint8_t> bmp_register_;
    std::optional<EnvTime> bmp_ready_;
    unsigned bmp_index_ = 0;
};

class EnvSession {
public:
    explicit EnvSession(EnvTransport& transport) : transport_(transport) {}
    EnvSession(const EnvSession&) = delete;
    EnvSession& operator=(const EnvSession&) = delete;

    void select(EnvRoute route);
    bool toggle(EnvTime now);
    void stop();
    bool advance(EnvTime now);
    std::optional<EnvTime> wakeup() const;

    EnvState state() const { return state_; }
    EnvRoute route() const { return route_; }
    EnvHealth sht_health() const { return sht_.health; }
    EnvHealth bmp_health() const { return bmp_.health; }
    EnvTime now() const { return now_; }
    EnvTime window_start() const;
    EnvReading reading(EnvMetric metric) const;
    std::optional<EnvRange> range(EnvMetric metric) const;
    const std::deque<EnvSample>& history() const { return history_; }

private:
    enum class Stage { idle, status, status_retry, data, data_retry };
    struct Sensor {
        EnvHealth health = EnvHealth::unavailable;
        Stage stage = Stage::idle;
        EnvTime due{};
        bool initialized = false;
        void fail() { health = EnvHealth::error; stage = Stage::idle; }
    };

    void begin_cycle(EnvTime now);
    void trigger_sht(EnvTime now);
    void advance_sht(EnvTime now);
    void prepare_bmp(EnvTime now, bool retry);
    void trigger_bmp(EnvTime now);
    void advance_bmp(EnvTime now);
    bool read_bmp(std::uint8_t reg, std::uint8_t* data, std::size_t size, EnvTime now);
    void publish(EnvTime now);
    void cancel_cycle();

    EnvTransport& transport_;
    EnvRoute route_ = EnvRoute::unknown;
    EnvState state_ = EnvState::blocked;
    Sensor sht_;
    Sensor bmp_;
    std::array<double, 12> coefficients_{};
    EnvTime started_{};
    EnvTime now_{};
    EnvTime next_sample_{};
    bool in_cycle_ = false;
    bool gap_before_ = false;
    EnvValues pending_{};
    EnvValues latest_{};
    std::array<EnvTime, 3> fresh_at_{};
    std::deque<EnvSample> history_;
};

} // namespace zml

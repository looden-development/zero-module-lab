#include "envii.hpp"

#include <algorithm>
#include <cmath>

namespace zml {
namespace {

using namespace std::chrono_literals;
constexpr std::uint8_t sht_address = 0x44;
constexpr std::uint8_t bmp_address = 0x76;
constexpr auto sample_interval = 1s;
constexpr auto stale_after = 2s;
constexpr std::uint8_t bmp_busy = 0x09; // measuring and im_update

unsigned word(std::uint8_t high, std::uint8_t low)
{
    return (unsigned{high} << 8) | low;
}

bool valid_crc(const std::uint8_t* data)
{
    return sht30_crc(data[0], data[1]) == data[2];
}

unsigned adc(const std::uint8_t* data)
{
    return (word(data[0], data[1]) << 4) | (data[2] >> 4);
}

std::optional<double> pressure_hpa(const std::array<double, 12>& calibration,
                                   unsigned raw_t, unsigned raw_p)
{
    if (raw_t == 0x80000 || raw_p == 0x80000) {
        return std::nullopt;
    }
    const auto [t1, t2, t3, p1, p2, p3, p4, p5, p6, p7, p8, p9] = calibration;

    // Bosch BMP280 datasheet §8.1. Derive t_fine from this same BMP280 sample.
    const double t_delta = raw_t / 131072.0 - t1 / 8192.0;
    const auto t_fine = static_cast<std::int32_t>((raw_t / 16384.0 - t1 / 1024.0) * t2 +
                                                  t_delta * t_delta * t3);
    const double half = t_fine / 2.0 - 64000.0;
    const double offset = ((half * half * p6 / 32768.0 + half * p5 * 2.0) / 4.0) + p4 * 65536.0;
    const double gain = (1.0 + (p3 * half * half / 524288.0 + p2 * half) /
                                       (524288.0 * 32768.0)) * p1;
    if (gain <= 0.0) {
        return std::nullopt;
    }
    double pressure = (1048576.0 - raw_p - offset / 4096.0) * 6250.0 / gain;
    pressure += (p9 * pressure * pressure / 2147483648.0 + pressure * p8 / 32768.0 + p7) / 16.0;
    const double hpa = pressure / 100.0;
    return std::isfinite(hpa) && hpa >= 300.0 && hpa <= 1100.0 ? std::optional{hpa} : std::nullopt;
}

} // namespace

bool env_connects(const EnvSample& before, const EnvSample& after, EnvMetric metric)
{
    const auto index = static_cast<std::size_t>(metric);
    return !after.gap_before && after.at - before.at < 2s &&
           before.values[index] && after.values[index];
}

std::uint8_t sht30_crc(std::uint8_t high, std::uint8_t low)
{
    std::uint8_t crc = 0xff;
    for (const auto byte : {high, low}) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = static_cast<std::uint8_t>((crc << 1) ^ ((crc & 0x80) ? 0x31 : 0));
        }
    }
    return crc;
}

void EnvSession::select(EnvRoute route)
{
    cancel_cycle();
    route_ = route;
    state_ = route == EnvRoute::mock ? EnvState::ready : EnvState::blocked;
    sht_ = {};
    bmp_ = {};
    started_ = now_ = {};
    latest_ = {};
    history_.clear();
    gap_before_ = false;
}

bool EnvSession::toggle(EnvTime now)
{
    if (route_ != EnvRoute::mock) {
        return false;
    }
    if (state_ == EnvState::running) {
        cancel_cycle();
        gap_before_ = true;
        state_ = EnvState::paused;
        return true;
    }
    if (state_ == EnvState::failed) {
        select(EnvRoute::mock);
    }
    if (state_ == EnvState::ready) {
        started_ = now;
        next_sample_ = now;
    } else {
        next_sample_ = std::max(next_sample_, now);
    }
    state_ = EnvState::running;
    now_ = now;
    return true;
}

void EnvSession::stop()
{
    select(EnvRoute::unknown);
}

void EnvSession::cancel_cycle()
{
    in_cycle_ = false;
    pending_ = {};
    sht_.stage = Stage::idle;
    bmp_.stage = Stage::idle;
}

void EnvSession::begin_cycle(EnvTime now)
{
    gap_before_ = gap_before_ || (!history_.empty() && now >= next_sample_ + sample_interval);
    next_sample_ = now + sample_interval;
    in_cycle_ = true;
    if (sht_.health != EnvHealth::error) {
        if (sht_.initialized) {
            trigger_sht(now);
        } else if (transport_.write(sht_address, {0xf3, 0x2d}, now)) {
            sht_.stage = Stage::status;
            sht_.due = now + 1ms;
        } else {
            sht_.fail();
        }
    }
    if (bmp_.health != EnvHealth::error) {
        if (bmp_.initialized) {
            trigger_bmp(now);
        } else {
            std::uint8_t id{};
            if (read_bmp(0xd0, &id, 1, now) && id == 0x58) {
                prepare_bmp(now, false);
            } else {
                bmp_.fail();
            }
        }
    }
}

void EnvSession::trigger_sht(EnvTime now)
{
    if (!transport_.write(sht_address, {0x24, 0x00}, now)) {
        sht_.fail();
        return;
    }
    sht_.stage = Stage::data;
    sht_.due = now + 20ms;
}

void EnvSession::advance_sht(EnvTime now)
{
    if (sht_.stage == Stage::status) {
        std::uint8_t status[3]{};
        if (transport_.read(sht_address, status, sizeof status, now) != sizeof status ||
            !valid_crc(status) || (status[0] & 0x20)) {
            sht_.fail();
            return;
        }
        sht_.initialized = true;
        trigger_sht(now);
        return;
    }

    std::uint8_t data[6]{};
    if (transport_.read(sht_address, data, sizeof data, now) != sizeof data ||
        !valid_crc(data) || !valid_crc(data + 3)) {
        sht_.fail();
        return;
    }
    const double temperature = -45.0 + 175.0 * word(data[0], data[1]) / 65535.0;
    if (temperature < 0.0 || temperature > 60.0) {
        sht_.fail();
        return;
    }
    pending_[0] = temperature;
    pending_[1] = 100.0 * word(data[3], data[4]) / 65535.0;
    sht_.health = EnvHealth::ready;
    sht_.stage = Stage::idle;
}

bool EnvSession::read_bmp(std::uint8_t reg, std::uint8_t* data, std::size_t size, EnvTime now)
{
    return transport_.write(bmp_address, {reg}, now) &&
           transport_.read(bmp_address, data, size, now) == size;
}

void EnvSession::prepare_bmp(EnvTime now, bool retry)
{
    std::uint8_t status{};
    if (!read_bmp(0xf3, &status, 1, now)) {
        bmp_.fail();
        return;
    }
    if (status & bmp_busy) {
        if (retry) {
            bmp_.fail();
        } else {
            bmp_.stage = Stage::status_retry;
            bmp_.due = now + 5ms;
        }
        return;
    }
    std::uint8_t ctrl{}, config{}, trim[24]{};
    if (!read_bmp(0xf4, &ctrl, 1, now) || (ctrl & 0x03) ||
        !read_bmp(0xf5, &config, 1, now) || (config & 0x1d) ||
        !read_bmp(0x88, trim, sizeof trim, now) ||
        std::all_of(std::begin(trim), std::end(trim), [](auto byte) { return byte == 0; }) ||
        std::all_of(std::begin(trim), std::end(trim), [](auto byte) { return byte == 0xff; })) {
        bmp_.fail();
        return;
    }
    for (std::size_t i = 0; i < coefficients_.size(); ++i) {
        const int raw = static_cast<int>(word(trim[2 * i + 1], trim[2 * i]));
        const bool signed_coefficient = i != 0 && i != 3;
        coefficients_[i] = signed_coefficient && raw >= 0x8000 ? raw - 0x10000 : raw;
    }
    if (coefficients_[3] == 0) {
        bmp_.fail();
        return;
    }
    bmp_.initialized = true;
    trigger_bmp(now);
}

void EnvSession::trigger_bmp(EnvTime now)
{
    if (!transport_.write(bmp_address, {0xf4, 0x25}, now)) {
        bmp_.fail();
        return;
    }
    bmp_.stage = Stage::data;
    bmp_.due = now + 10ms;
}

void EnvSession::advance_bmp(EnvTime now)
{
    if (bmp_.stage == Stage::status_retry) {
        prepare_bmp(now, true);
        return;
    }
    std::uint8_t status{};
    if (!read_bmp(0xf3, &status, 1, now)) {
        bmp_.fail();
        return;
    }
    if (status & bmp_busy) {
        if (bmp_.stage == Stage::data_retry) {
            bmp_.fail();
        } else {
            bmp_.stage = Stage::data_retry;
            bmp_.due = now + 5ms;
        }
        return;
    }
    std::uint8_t data[6]{};
    if (read_bmp(0xf7, data, sizeof data, now)) {
        pending_[2] = pressure_hpa(coefficients_, adc(data + 3), adc(data));
    }
    if (pending_[2]) {
        bmp_.health = EnvHealth::ready;
        bmp_.stage = Stage::idle;
    } else {
        bmp_.fail();
    }
}

EnvTime EnvSession::window_start() const
{
    return std::max(started_, now_ - env_window);
}

EnvReading EnvSession::reading(EnvMetric metric) const
{
    const auto index = static_cast<std::size_t>(metric);
    const auto health = metric == EnvMetric::pressure ? bmp_.health : sht_.health;
    const auto value = health == EnvHealth::ready ? latest_[index] : std::nullopt;
    return {value, value && now_ - fresh_at_[index] >= stale_after};
}

std::optional<EnvRange> EnvSession::range(EnvMetric metric) const
{
    std::optional<EnvRange> result;
    for (const auto& sample : history_) {
        const auto value = sample.values[static_cast<std::size_t>(metric)];
        if (value) {
            if (!result) {
                result = EnvRange{*value, *value};
            } else {
                result->min = std::min(result->min, *value);
                result->max = std::max(result->max, *value);
            }
        }
    }
    return result;
}

void EnvSession::publish(EnvTime now)
{
    if (history_.size() == env_capacity) {
        history_.pop_front();
    }
    history_.push_back({now, pending_, gap_before_});
    for (std::size_t i = 0; i < pending_.size(); ++i) {
        if (pending_[i]) {
            latest_[i] = pending_[i];
            fresh_at_[i] = now;
        }
    }
    gap_before_ = false;
    cancel_cycle();
    if (sht_.health == EnvHealth::error && bmp_.health == EnvHealth::error) {
        state_ = EnvState::failed;
    }
}

bool EnvSession::advance(EnvTime now)
{
    bool changed = false;
    for (std::size_t i = 0; i < latest_.size(); ++i) {
        const auto expiry = fresh_at_[i] + stale_after;
        changed |= latest_[i] && now_ < expiry && now >= expiry;
    }
    now_ = now;
    while (!history_.empty() && history_.front().at <= now - env_window) {
        history_.pop_front();
        changed = true;
    }
    if (state_ != EnvState::running) {
        return changed;
    }
    if (in_cycle_ && now >= next_sample_) {
        // A delayed event loop must not publish the abandoned conversion as fresh.
        cancel_cycle();
        gap_before_ = true;
    }
    if (!in_cycle_ && now >= next_sample_) {
        begin_cycle(now);
    }
    if (sht_.stage != Stage::idle && now >= sht_.due) {
        advance_sht(now);
    }
    if (bmp_.stage != Stage::idle && now >= bmp_.due) {
        advance_bmp(now);
    }
    if (in_cycle_ && sht_.stage == Stage::idle && bmp_.stage == Stage::idle) {
        publish(now);
        return true;
    }
    return changed;
}

std::optional<EnvTime> EnvSession::wakeup() const
{
    std::optional<EnvTime> next;
    const auto consider = [&](EnvTime time) {
        if (!next || time < *next) {
            next = time;
        }
    };
    if (state_ == EnvState::running) {
        if (!in_cycle_) {
            consider(next_sample_);
        }
        for (const auto* sensor : {&sht_, &bmp_}) {
            if (sensor->stage != Stage::idle) {
                consider(sensor->due);
            }
        }
    }
    if (!history_.empty()) {
        consider(history_.front().at + env_window);
    }
    for (std::size_t i = 0; i < latest_.size(); ++i) {
        if (latest_[i] && fresh_at_[i] + stale_after > now_) {
            consider(fresh_at_[i] + stale_after);
        }
    }
    return next;
}

} // namespace zml

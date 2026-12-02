#include "envii.hpp"

#include <algorithm>

namespace zml {
namespace {

using namespace std::chrono_literals;

// Bosch BMP280 datasheet §3.12 sample trim values, in register order.
constexpr std::array<std::uint8_t, 24> trim{
    0x70, 0x6b, 0x43, 0x67, 0x18, 0xfc, 0x7d, 0x8e, 0x43, 0xd6, 0xd0, 0x0b,
    0x27, 0x0b, 0x8c, 0x00, 0xf9, 0xff, 0x8c, 0x3c, 0xf8, 0xc6, 0x70, 0x17,
};

unsigned variation(unsigned index)
{
    const unsigned position = index % 20;
    return position <= 10 ? position : 20 - position;
}

void word_with_crc(std::uint8_t* output, unsigned value)
{
    output[0] = static_cast<std::uint8_t>(value >> 8);
    output[1] = static_cast<std::uint8_t>(value);
    output[2] = sht30_crc(output[0], output[1]);
}

void encode_adc(std::uint8_t* output, unsigned value)
{
    output[0] = static_cast<std::uint8_t>(value >> 12);
    output[1] = static_cast<std::uint8_t>(value >> 4);
    output[2] = static_cast<std::uint8_t>(value << 4);
}

} // namespace

bool MockEnvTransport::write(std::uint8_t address, std::initializer_list<std::uint8_t> bytes,
                             EnvTime now)
{
    if (address == 0x44 && bytes.size() == 2) {
        const auto* command = bytes.begin();
        if (command[0] == 0xf3 && command[1] == 0x2d) {
            sht_reply_ = ShtReply::status;
            sht_ready_ = now + 1ms;
            sht_index_ = 0;
            return true;
        }
        if (command[0] == 0x24 && command[1] == 0x00) {
            sht_reply_ = ShtReply::measurement;
            sht_ready_ = now + 15ms;
            return true;
        }
    }
    if (address != 0x76) {
        return false;
    }

    if (bytes.size() == 2 && bytes.begin()[0] == 0xf4 && bytes.begin()[1] == 0x25) {
        bmp_ready_ = now + 6400us;
        return true;
    }
    if (bytes.size() == 1) {
        const auto reg = *bytes.begin();
        switch (reg) {
        case 0xd0: case 0xf3: case 0xf4: case 0xf5: case 0x88: case 0xf7:
            bmp_register_ = reg;
            return true;
        }
    }
    return false;
}

std::size_t MockEnvTransport::read(std::uint8_t address, std::uint8_t* bytes, std::size_t size,
                                   EnvTime now)
{
    if (address == 0x44 && now >= sht_ready_) {
        if (sht_reply_ == ShtReply::status && size == 3) {
            word_with_crc(bytes, 0x0010); // Reset flag, heater off.
        } else if (sht_reply_ == ShtReply::measurement && size == 6) {
            const auto delta = variation(sht_index_++);
            word_with_crc(bytes, 25900 + 67 * delta);
            word_with_crc(bytes + 3, 29500 + 153 * delta);
        } else {
            return 0;
        }
        sht_reply_ = ShtReply::none;
        return size;
    }
    if (address != 0x76 || !bmp_register_) {
        return 0;
    }

    const auto reg = *bmp_register_;
    bmp_register_.reset();
    const bool busy = bmp_ready_ && now < *bmp_ready_;
    if (size == 1) {
        switch (reg) {
        case 0xd0: bytes[0] = scenario_ == Scenario::bad_pressure_id ? 0x00 : 0x58; return 1;
        case 0xf3: bytes[0] = busy ? 0x08 : 0x00; return 1;
        case 0xf4: bytes[0] = busy ? 0x25 : 0x00; return 1;
        case 0xf5: bytes[0] = 0; return 1;
        }
    }
    if (reg == 0x88 && size == trim.size()) {
        std::copy(trim.begin(), trim.end(), bytes);
        return size;
    }
    if (reg == 0xf7 && size == 6 && bmp_ready_ && !busy) {
        const auto delta = variation(bmp_index_++);
        encode_adc(bytes, 415148 - 89 * delta); // Pressure registers at F7–F9.
        encode_adc(bytes + 3, 519888 + 32 * delta);
        bmp_ready_.reset();
        return size;
    }
    return 0;
}

} // namespace zml

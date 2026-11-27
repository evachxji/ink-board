#pragma once
#include <cstddef>
#include <cstdint>

namespace panel {

inline uint8_t shtc3_crc(const uint8_t *data, std::size_t size) {
    uint8_t crc = 0xff;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31)
                               : static_cast<uint8_t>(crc << 1);
    }
    return crc;
}

inline bool shtc3_decode(const uint8_t bytes[6], float &temperature, float &humidity) {
    if (!bytes || shtc3_crc(bytes, 2) != bytes[2] ||
        shtc3_crc(bytes + 3, 2) != bytes[5]) return false;
    const uint16_t raw_temperature = (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
    const uint16_t raw_humidity = (static_cast<uint16_t>(bytes[3]) << 8) | bytes[4];
    // Waveshare's official example applies 4 C compensation for onboard heating.
    temperature = 175.0f * raw_temperature / 65536.0f - 45.0f - 4.0f;
    humidity = 100.0f * raw_humidity / 65536.0f;
    return true;
}

}  // namespace panel

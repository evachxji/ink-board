#include <cassert>
#include <cmath>
#include <cstdio>
#include "shtc3_utils.h"

int main() {
    const uint8_t sample[] = {0xbe, 0xef};
    assert(panel::shtc3_crc(sample, 2) == 0x92);
    uint8_t bytes[6] = {0x80, 0x00, 0, 0x80, 0x00, 0};
    bytes[2] = panel::shtc3_crc(bytes, 2);
    bytes[5] = panel::shtc3_crc(bytes + 3, 2);
    float temperature = 0, humidity = 0;
    assert(panel::shtc3_decode(bytes, temperature, humidity));
    assert(std::fabs(temperature - 38.5f) < 0.01f);
    assert(std::fabs(humidity - 50.0f) < 0.01f);
    bytes[2] ^= 1;
    assert(!panel::shtc3_decode(bytes, temperature, humidity));
    std::puts("shtc3_utils tests passed");
    return 0;
}

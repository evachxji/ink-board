#pragma once

namespace panel {

inline int percent_of_total(int part, int total) {
    if (part <= 0 || total <= 0) return 0;
    if (part >= total) return 100;
    return static_cast<int>((static_cast<long long>(part) * 100 + total / 2) / total);
}

inline int wifi_bars(int rssi) {
    if (rssi >= 0 || rssi < -85) return 0;
    if (rssi >= -55) return 4;
    if (rssi >= -65) return 3;
    if (rssi >= -75) return 2;
    return 1;
}

inline int battery_percent_from_mv(int millivolts) {
    if (millivolts <= 3000) return 0;
    if (millivolts >= 4200) return 100;
    return (millivolts - 3000) * 100 / 1200;
}

}  // namespace panel

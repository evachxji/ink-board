#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace panel {

inline int clamp_percent(int value) {
    return value < 0 ? 0 : (value > 100 ? 100 : value);
}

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

inline uint32_t remaining_after(uint32_t remaining, uint32_t elapsed) {
    return elapsed >= remaining ? 0 : remaining - elapsed;
}

inline bool format_countdown(uint32_t seconds, char *out, std::size_t size) {
    if (!out || size == 0) return false;
    const uint32_t hours = seconds / 3600;
    const uint32_t minutes = (seconds % 3600) / 60;
    const int written = std::snprintf(out, size, "%luh%02lum",
                                      static_cast<unsigned long>(hours),
                                      static_cast<unsigned long>(minutes));
    if (written < 0 || static_cast<std::size_t>(written) >= size) {
        out[0] = '\0';
        return false;
    }
    return true;
}

inline bool format_quota_caption(uint32_t reset_seconds, int remaining_percent,
                                  char *out, std::size_t size, bool weekly = false) {
    if (!out || size == 0) return false;
    char countdown[16];
    int count = 0;
    const uint32_t hours = reset_seconds / 3600;
    const uint32_t minutes = (reset_seconds % 3600) / 60;
    if (weekly && reset_seconds > 86400) {
        const uint32_t days = reset_seconds / 86400;
        const uint32_t day_hours = (reset_seconds % 86400) / 3600;
        if (day_hours > 0)
            count = std::snprintf(countdown, sizeof(countdown), "%lud%luh",
                                  static_cast<unsigned long>(days),
                                  static_cast<unsigned long>(day_hours));
        else
            count = std::snprintf(countdown, sizeof(countdown), "%lud",
                                  static_cast<unsigned long>(days));
    } else if (weekly) {
        if (hours > 0)
            count = std::snprintf(countdown, sizeof(countdown), "%luh",
                                  static_cast<unsigned long>(hours));
        else
            count = std::snprintf(countdown, sizeof(countdown), "%lum",
                                  static_cast<unsigned long>(minutes));
    } else if (hours > 0 && minutes > 0) {
        if (!format_countdown(reset_seconds, countdown, sizeof(countdown))) return false;
    } else if (hours > 0) {
        count = std::snprintf(countdown, sizeof(countdown), "%luh",
                              static_cast<unsigned long>(hours));
    } else {
        count = std::snprintf(countdown, sizeof(countdown), "%lum",
                              static_cast<unsigned long>(minutes));
    }
    if (count < 0 || static_cast<std::size_t>(count) >= sizeof(countdown)) return false;
    const int written = std::snprintf(out, size, "%s/%d%%", countdown,
                                      clamp_percent(remaining_percent));
    if (written < 0 || static_cast<std::size_t>(written) >= size) {
        out[0] = '\0';
        return false;
    }
    return true;
}


}  // namespace panel

#pragma once
#include <cstdint>

constexpr int64_t kSntpIntervalUs = 30LL * 60 * 1000000;
constexpr int64_t kLocationIntervalUs = 24LL * 60 * 60 * 1000000;
constexpr uint32_t kParallelFetchMinFreeBytes = 24 * 1024;

inline bool parallel_fetch_available(uint32_t free_internal_bytes, bool worker_ready) {
    return worker_ready && free_internal_bytes >= kParallelFetchMinFreeBytes;
}

inline bool refresh_due(int64_t last_success_us, int64_t now_us, int64_t interval_us) {
    return last_success_us <= 0 || now_us < last_success_us ||
           now_us - last_success_us >= interval_us;
}

struct KeyDebounce {
    bool raw_pressed = false;
    bool stable_pressed = false;
    uint32_t changed_at_ms = 0;

    bool update(bool pressed, uint32_t now_ms) {
        if (pressed != raw_pressed) {
            raw_pressed = pressed;
            changed_at_ms = now_ms;
        }
        if (pressed != stable_pressed && now_ms - changed_at_ms >= 40) {
            stable_pressed = pressed;
            if (stable_pressed) return true;
        }
        return false;
    }
};

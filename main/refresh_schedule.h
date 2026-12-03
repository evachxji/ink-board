#pragma once
#include <cstdint>

constexpr int64_t kSntpIntervalUs = 30LL * 60 * 1000000;
constexpr int64_t kLocationIntervalUs = 24LL * 60 * 60 * 1000000;
constexpr uint32_t kParallelFetchMinFreeBytes = 24 * 1024;
constexpr uint32_t kThirdFetchMinFreeBytes = 48 * 1024;
constexpr uint32_t kThirdFetchMinLowWaterBytes = 24 * 1024;

inline bool parallel_fetch_available(uint32_t free_internal_bytes, bool worker_ready) {
    return worker_ready && free_internal_bytes >= kParallelFetchMinFreeBytes;
}

inline bool third_fetch_available(uint32_t free_internal_bytes, uint32_t minimum_free_bytes,
                                  bool worker_ready, bool audio_ready) {
    return worker_ready && audio_ready && free_internal_bytes >= kThirdFetchMinFreeBytes &&
           minimum_free_bytes >= kThirdFetchMinLowWaterBytes;
}

constexpr int kHttpFetchHeaderMaxAttempts = 3;
inline bool http_fetch_header_retry_due(int error, int attempt) {
    return error == 0x7004 && attempt > 0 && attempt < kHttpFetchHeaderMaxAttempts;
}

inline bool refresh_due(int64_t last_success_us, int64_t now_us, int64_t interval_us) {
    return last_success_us <= 0 || now_us < last_success_us ||
           now_us - last_success_us >= interval_us;
}

inline int64_t panel_sleep_timeout_us(int64_t now_us, int64_t last_minute_s, int64_t last_fetch_s) {
    const int64_t next_minute_us = (last_minute_s + 60) * 1000000;
    const int64_t next_fetch_us = (last_fetch_s + 300) * 1000000;
    const int64_t next_us = next_minute_us < next_fetch_us ? next_minute_us : next_fetch_us;
    return next_us > now_us ? next_us - now_us : 0;
}

constexpr uint32_t kKeyLongPressMs = 800;
constexpr uint32_t kBootLongPressMs = 5000;
enum class KeyEvent { kNone, kShortPress, kLongPress };

struct KeyDebounce {
    bool raw_pressed = false;
    bool stable_pressed = false;
    uint32_t changed_at_ms = 0;
    uint32_t pressed_at_ms = 0;
    bool long_sent = false;
    uint32_t long_press_ms;

    KeyDebounce(uint32_t long_press_duration_ms = kKeyLongPressMs)
        : long_press_ms(long_press_duration_ms) {}

    bool polling_active() const { return raw_pressed || stable_pressed; }

    KeyEvent update(bool pressed, uint32_t now_ms) {
        if (pressed != raw_pressed) {
            raw_pressed = pressed;
            changed_at_ms = now_ms;
        }
        if (pressed != stable_pressed && now_ms - changed_at_ms >= 40) {
            stable_pressed = pressed;
            if (stable_pressed) {
                pressed_at_ms = now_ms;
                long_sent = false;
            } else if (!long_sent) {
                return KeyEvent::kShortPress;
            }
        }
        if (stable_pressed && !long_sent && now_ms - pressed_at_ms >= long_press_ms) {
            long_sent = true;
            return KeyEvent::kLongPress;
        }
        return KeyEvent::kNone;
    }
};

#include <cassert>
#include <cstdint>
#include <cstdio>
#include "refresh_schedule.h"

int main() {
    assert(refresh_due(0, 1, 1000));
    assert(!refresh_due(1000, 1999, 1000));
    assert(refresh_due(1000, 2000, 1000));
    assert(refresh_due(100, 50, 1000));  // Monotonic counter restart/overflow is safe.
    assert(kSntpIntervalUs == 30LL * 60 * 1000000);
    assert(kLocationIntervalUs == 24LL * 60 * 60 * 1000000);

    // 低功耗面板睡到最近的本地分钟任务或 5 分钟网络任务。
    assert(panel_sleep_timeout_us(10LL * 1000000, 0, 0) == 50LL * 1000000);
    assert(panel_sleep_timeout_us(70LL * 1000000, 0, 0) == 0);
    assert(panel_sleep_timeout_us(70LL * 1000000, 60, 0) == 50LL * 1000000);
    assert(panel_sleep_timeout_us(301LL * 1000000, 240, 0) == 0);
    assert(panel_sleep_timeout_us(299LL * 1000000, 290, 0) == 1000000);

    assert(!parallel_fetch_available(kParallelFetchMinFreeBytes - 1, true));
    assert(parallel_fetch_available(kParallelFetchMinFreeBytes, true));
    assert(parallel_fetch_available(kParallelFetchMinFreeBytes * 2, true));
    assert(!parallel_fetch_available(kParallelFetchMinFreeBytes * 2, false));

    // 第三路只在当前内存与历史最低余量都充足、音频空闲时开启。
    assert(!third_fetch_available(kThirdFetchMinFreeBytes - 1, 64 * 1024, true, true));
    assert(!third_fetch_available(kThirdFetchMinFreeBytes, kThirdFetchMinLowWaterBytes - 1, true, true));
    assert(!third_fetch_available(kThirdFetchMinFreeBytes, kThirdFetchMinLowWaterBytes, false, true));
    assert(!third_fetch_available(kThirdFetchMinFreeBytes, kThirdFetchMinLowWaterBytes, true, false));
    assert(third_fetch_available(kThirdFetchMinFreeBytes, kThirdFetchMinLowWaterBytes, true, true));

    // The observed Eastmoney header-read failure gets three fresh connection attempts.
    assert(http_fetch_header_retry_due(0x7004, 1));
    assert(http_fetch_header_retry_due(0x7004, 2));
    assert(!http_fetch_header_retry_due(0x7004, 3));
    assert(!http_fetch_header_retry_due(0x7002, 1));
    assert(!http_fetch_header_retry_due(0, 1));

    KeyDebounce key;
    assert(key.update(true, 100) == KeyEvent::kNone);
    assert(key.update(true, 139) == KeyEvent::kNone);
    assert(key.update(true, 140) == KeyEvent::kNone);
    assert(key.update(true, 200) == KeyEvent::kNone);
    assert(key.update(false, 210) == KeyEvent::kNone);
    assert(key.update(false, 250) == KeyEvent::kShortPress);
    assert(key.update(true, 260) == KeyEvent::kNone);
    assert(key.update(false, 270) == KeyEvent::kNone);  // Bounce before 40 ms: no press event.
    assert(key.update(true, 300) == KeyEvent::kNone);
    assert(key.update(true, 340) == KeyEvent::kNone);

    // light sleep 可能完全跳过松开采样；面板必须在消抖状态稳定后才能再次休眠。
    KeyDebounce slept_key;
    assert(slept_key.update(true, 100) == KeyEvent::kNone);
    assert(slept_key.update(true, 140) == KeyEvent::kNone);
    assert(slept_key.polling_active());
    // 下一次 update 时按钮已经松开；40 ms 内继续轮询，不能进入 light sleep。
    assert(slept_key.update(false, 500) == KeyEvent::kNone);
    assert(slept_key.polling_active());
    assert(slept_key.update(false, 539) == KeyEvent::kNone);
    assert(slept_key.polling_active());
    assert(slept_key.update(false, 540) == KeyEvent::kShortPress);
    assert(!slept_key.polling_active());
    // 第二次短按仍产生事件，面板据此从待办切回 Kimi。
    assert(slept_key.update(true, 600) == KeyEvent::kNone);
    assert(slept_key.polling_active());
    assert(slept_key.update(true, 640) == KeyEvent::kNone);
    assert(slept_key.update(false, 700) == KeyEvent::kNone);
    assert(slept_key.update(false, 740) == KeyEvent::kShortPress);
    assert(!slept_key.polling_active());

    // 短按只在松开消抖后产生切换事件，不触发长按刷新。
    KeyDebounce short_key;
    assert(short_key.update(true, 0) == KeyEvent::kNone);
    assert(short_key.update(true, 40) == KeyEvent::kNone);
    assert(short_key.update(true, kKeyLongPressMs - 1) == KeyEvent::kNone);
    assert(short_key.update(false, kKeyLongPressMs) == KeyEvent::kNone);
    assert(short_key.update(false, kKeyLongPressMs + 39) == KeyEvent::kNone);
    assert(short_key.update(false, kKeyLongPressMs + 40) == KeyEvent::kShortPress);

    // 达到 800 ms 只发一次长按；随后松开不再补发短按。
    KeyDebounce long_key;
    assert(long_key.update(true, 100) == KeyEvent::kNone);
    assert(long_key.update(true, 140) == KeyEvent::kNone);
    assert(long_key.update(true, 939) == KeyEvent::kNone);
    assert(long_key.update(true, 940) == KeyEvent::kLongPress);
    assert(long_key.update(true, 2000) == KeyEvent::kNone);
    assert(long_key.update(false, 2100) == KeyEvent::kNone);
    assert(long_key.update(false, 2140) == KeyEvent::kNone);

    // BOOT 独立使用 5 秒长按，达到阈值只触发一次，松开不补发短按。
    KeyDebounce boot_key(kBootLongPressMs);
    assert(boot_key.update(true, 100) == KeyEvent::kNone);
    assert(boot_key.update(true, 140) == KeyEvent::kNone);
    assert(boot_key.update(true, 5139) == KeyEvent::kNone);
    assert(boot_key.update(true, 5140) == KeyEvent::kLongPress);
    assert(boot_key.update(true, 9000) == KeyEvent::kNone);
    assert(boot_key.update(false, 9040) == KeyEvent::kNone);
    assert(boot_key.update(false, 9080) == KeyEvent::kNone);

    // 5 秒前松开仍是短按，用于切换 AI / 纯面板模式。
    KeyDebounce short_boot(kBootLongPressMs);
    assert(short_boot.update(true, 100) == KeyEvent::kNone);
    assert(short_boot.update(true, 140) == KeyEvent::kNone);
    assert(short_boot.update(false, 5000) == KeyEvent::kNone);
    assert(short_boot.update(false, 5040) == KeyEvent::kShortPress);

    std::puts("refresh_schedule tests passed");
    return 0;
}

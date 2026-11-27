#include <cassert>
#include <cstdio>
#include <cstring>
#include "panel_utils.h"

int main() {
    using namespace panel;
    assert(clamp_percent(-3) == 0);
    assert(clamp_percent(42) == 42);
    assert(clamp_percent(108) == 100);
    assert(percent_of_total(3482, 5482) == 64);
    assert(percent_of_total(1786, 5482) == 33);
    assert(percent_of_total(1, 0) == 0);
    assert(wifi_bars(0) == 0);
    assert(wifi_bars(-91) == 0);
    assert(wifi_bars(-82) == 1);
    assert(wifi_bars(-72) == 2);
    assert(wifi_bars(-62) == 3);
    assert(wifi_bars(-52) == 4);
    assert(remaining_after(60, 30) == 30);
    assert(remaining_after(60, 61) == 0);
    assert(battery_percent_from_mv(2999) == 0);
    assert(battery_percent_from_mv(3000) == 0);
    assert(battery_percent_from_mv(3600) == 50);
    assert(battery_percent_from_mv(4116) == 93);
    assert(battery_percent_from_mv(4200) == 100);
    assert(battery_percent_from_mv(4300) == 100);
    char value[24];
    assert(format_countdown(2880, value, sizeof(value)));
    assert(std::strcmp(value, "0h48m") == 0);
    assert(format_countdown(265500, value, sizeof(value)));
    assert(std::strcmp(value, "73h45m") == 0);
    assert(format_countdown(435960, value, sizeof(value)));
    assert(std::strcmp(value, "121h06m") == 0);
    assert(!format_countdown(60, value, 4));
    assert(format_quota_caption(8040, 68, value, sizeof(value)));
    assert(std::strcmp(value, "2h14m/68%") == 0);
    assert(format_quota_caption(265500, 85, value, sizeof(value)));
    assert(std::strcmp(value, "73h45m/85%") == 0);
    assert(format_quota_caption(265500, 85, value, sizeof(value), true));
    assert(std::strcmp(value, "3d1h/85%") == 0);
    assert(format_quota_caption(435960, 63, value, sizeof(value), true));
    assert(std::strcmp(value, "5d1h/63%") == 0);
    assert(format_quota_caption(90000, 70, value, sizeof(value), true));
    assert(std::strcmp(value, "1d1h/70%") == 0);
    assert(format_quota_caption(2880, 42, value, sizeof(value)));
    assert(std::strcmp(value, "48m/42%") == 0);
    assert(format_quota_caption(7200, 68, value, sizeof(value)));
    assert(std::strcmp(value, "2h/68%") == 0);
    assert(format_quota_caption(82800, 85, value, sizeof(value), true));
    assert(std::strcmp(value, "23h/85%") == 0);
    assert(format_quota_caption(172800, 85, value, sizeof(value), true));
    assert(std::strcmp(value, "2d/85%") == 0);
    std::puts("panel_utils tests passed");
    return 0;
}

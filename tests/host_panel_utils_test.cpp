#include <cassert>
#include <cstdio>
#include <cstring>
#include "panel_utils.h"

int main() {
    using namespace panel;
    assert(percent_of_total(3482, 5482) == 64);
    assert(percent_of_total(1786, 5482) == 33);
    assert(percent_of_total(1, 0) == 0);
    assert(wifi_bars(0) == 0);
    assert(wifi_bars(-91) == 0);
    assert(wifi_bars(-82) == 1);
    assert(wifi_bars(-72) == 2);
    assert(wifi_bars(-62) == 3);
    assert(wifi_bars(-52) == 4);
    assert(battery_percent_from_mv(2999) == 0);
    assert(battery_percent_from_mv(3000) == 0);
    assert(battery_percent_from_mv(3600) == 50);
    assert(battery_percent_from_mv(4116) == 93);
    assert(battery_percent_from_mv(4200) == 100);
    assert(battery_percent_from_mv(4300) == 100);
    std::puts("panel_utils tests passed");
    return 0;
}

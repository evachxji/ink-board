#include <cassert>
#include <cstdio>
#include <cstring>
#include "panel_data.h"

int main() {
    panel::PanelData data = panel::demo_panel_data();
    assert(!data.clock_valid);
    assert(data.sensor_valid);
    assert(data.temperature == 23);
    assert(data.humidity == 56);
    assert(data.battery_percent == 93);
    assert(!data.weather_valid && !data.gold_valid && !data.breadth_valid);
    assert(!data.indices_valid[0] && !data.indices_valid[2]);
    assert(!data.kimi[0].interval.valid && !data.kimi[1].weekly.valid);
    data.kimi[0].interval = {68, 8040, true};
    data.kimi[0].weekly = {85, 265500, true};
    data.kimi[1].weekly = {63, 435960, true};

    panel::tick_panel(data, 60);
    assert(data.kimi[0].interval.reset_seconds == 7980);
    assert(data.kimi[1].weekly.reset_seconds == 435900);
    panel::tick_panel(data, 1000000);
    assert(data.kimi[0].interval.reset_seconds == 0);
    assert(data.kimi[0].weekly.reset_seconds == 0);

    std::tm now = {};
    now.tm_year = 126;
    now.tm_mon = 10;
    now.tm_mday = 27;
    now.tm_hour = 14;
    now.tm_min = 26;
    now.tm_wday = 5;
    panel::set_panel_clock(data, now);
    assert(data.clock_valid);
    assert(data.year == 2026 && data.month == 11 && data.day == 27);
    assert(data.hour == 14 && data.minute == 26 && data.weekday == 5);
    std::puts("panel_data tests passed");
    return 0;
}

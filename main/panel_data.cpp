#include "panel_data.h"
#include <cstring>
#include "panel_utils.h"

namespace panel {
namespace {
void age_quota(Quota &quota, uint32_t elapsed) {
    quota.reset_seconds = remaining_after(quota.reset_seconds, elapsed);
}
}

PanelData demo_panel_data() {
    PanelData data = {};
    data.wifi_strength = 0;
    data.battery_percent = 93;
    data.sensor_valid = true;
    data.temperature = 23;
    data.humidity = 56;
    std::strcpy(data.indices[0].name, "上证");
    std::strcpy(data.indices[1].name, "沪深300");
    std::strcpy(data.indices[2].name, "创业板");
    return data;
}

void clear_network_data(PanelData &data) {
    data.weather_valid = false;
    data.gold_valid = false;
    data.breadth_valid = false;
    for (int i = 0; i < 3; ++i) data.indices_valid[i] = false;
    for (int i = 0; i < 2; ++i) {
        data.kimi[i].interval.valid = false;
        data.kimi[i].weekly.valid = false;
    }
}

void tick_panel(PanelData &data, uint32_t elapsed_seconds) {
    for (int i = 0; i < 2; ++i) {
        age_quota(data.kimi[i].interval, elapsed_seconds);
        age_quota(data.kimi[i].weekly, elapsed_seconds);
    }
}

void set_panel_clock(PanelData &data, const std::tm &now) {
    data.clock_valid = true;
    data.year = now.tm_year + 1900;
    data.month = now.tm_mon + 1;
    data.day = now.tm_mday;
    data.hour = now.tm_hour;
    data.minute = now.tm_min;
    data.weekday = now.tm_wday;
}

}  // namespace panel

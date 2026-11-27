#pragma once

#include <cstdint>
#include "panel_data.h"

namespace panel {

bool parse_ip_location_json(const char *json, double &latitude, double &longitude);
int weather_icon_index(int weather_code);
bool parse_weather_api_json(const char *json, PanelData &data);
bool parse_market_api_json(const char *json, PanelData &data);
bool parse_breadth_api_json(const char *json, PanelData &data);
bool parse_kimi_api_json(const char *json, std::time_t now, int account, PanelData &data);

}  // namespace panel

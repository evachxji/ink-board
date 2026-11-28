#pragma once
#include "panel_data.h"

namespace panel_network {
enum class FetchRegion { kWeather, kMarket, kBreadth, kKimi01, kKimi02, kAll, kTime };
using FetchCallback = void (*)(FetchRegion region, void *context);
bool wifi_configured();
void start_weather_worker();
bool wait_for_wifi(uint32_t timeout_ms);
bool wifi_connected();
int signal_bars();
bool sync_time(uint32_t timeout_ms);
bool fetch_panel_data(panel::PanelData &data,
                      FetchCallback callback = nullptr, void *context = nullptr,
                      bool force_location = false, bool weather_only = false);
}

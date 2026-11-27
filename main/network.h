#pragma once
#include "panel_data.h"

namespace panel_network {
bool wifi_configured();
void start_wifi();
bool wait_for_wifi(uint32_t timeout_ms);
bool wifi_connected();
int signal_bars();
bool sync_time(uint32_t timeout_ms);
bool fetch_panel_data(panel::PanelData &data);
}

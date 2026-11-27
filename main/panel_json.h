#pragma once
#include "panel_data.h"

namespace panel {
// Applies recognized fields atomically. Missing/invalid fields keep their old values.
bool parse_panel_json(const char *json, PanelData &data);
}

#include <cassert>
#include <cstdio>
#include <cstring>
#include "panel_json.h"

int main() {
    panel::PanelData data = panel::demo_panel_data();
    const char *full = R"json({
      "weather":{"temperature":18},
      "gold":{"price":951.25},
      "market":{
        "indices":[
          {"name":"上证","value":3880.10,"change_percent":0.52},
          {"name":"沪深300","value":4610.20,"change_percent":0.65},
          {"name":"创业板","value":3050.30,"change_percent":-0.21}
        ],
        "up":3000,"down":2200
      },
      "kimi":[
        {"interval":{"percent":150,"reset_seconds":3600},
         "weekly":{"percent":71,"reset_seconds":7200}},
        {"interval":{"percent":-4,"reset_seconds":60},
         "weekly":{"percent":55,"reset_seconds":10800}}
      ]
    })json";
    assert(panel::parse_panel_json(full, data));
    assert(data.temperature == 18);
    assert(data.gold_price == 951.25);
    assert(data.stocks_up == 3000 && data.stocks_down == 2200);
    assert(std::strcmp(data.indices[1].name, "沪深300") == 0);
    assert(data.indices[2].value == 3050.30);
    assert(data.kimi[0].interval.percent == 100);
    assert(data.kimi[0].interval.reset_seconds == 3600);
    assert(data.kimi[0].weekly.percent == 71);
    assert(data.kimi[1].interval.percent == 0);

    const char *partial = "{\"gold\":{\"price\":960.00}}";
    assert(panel::parse_panel_json(partial, data));
    assert(data.gold_price == 960.00);
    assert(data.temperature == 18);
    assert(data.kimi[0].weekly.reset_seconds == 7200);

    assert(!panel::parse_panel_json("not json", data));
    assert(data.gold_price == 960.00);
    assert(!panel::parse_panel_json("{\"unknown\":123}", data));

    const char *safe = "{\"weather\":{\"temperature\":20},\"market\":{\"up\":-20}}";
    assert(panel::parse_panel_json(safe, data));
    assert(data.temperature == 20);
    assert(data.stocks_up == 0);
    std::puts("panel_json tests passed");
    return 0;
}

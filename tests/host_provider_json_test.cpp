#include <cassert>
#include <cstdio>
#include <ctime>
#include "provider_json.h"

int main() {
    panel::PanelData data = panel::demo_panel_data();
    double latitude = 0, longitude = 0;
    assert(panel::parse_ip_location_json(R"json({"success":true,"latitude":28.003352,"longitude":120.674231})json", latitude, longitude));
    assert(latitude == 28.003352 && longitude == 120.674231);
    assert(!panel::parse_ip_location_json(R"json({"success":false,"latitude":1,"longitude":2})json", latitude, longitude));
    assert(latitude == 28.003352 && longitude == 120.674231);
    const char *weather = R"json({"current":{"weather_code":3,"temperature_2m":18.5}})json";
    assert(panel::parse_weather_api_json(weather, data));
    assert(data.weather_code == 3 && data.weather_valid);
    assert(panel::weather_icon_index(0) == 0);
    assert(panel::weather_icon_index(3) == 2);
    assert(panel::weather_icon_index(65) == 5);
    assert(panel::weather_icon_index(95) == 6);
    assert(data.temperature == 23);  // Network weather never replaces the SHTC3 reading.
    assert(!panel::parse_weather_api_json("{}", data));

    const char *market = R"text(var hq_str_s_sh000001="上证指数,3664.02,-3.74,-0.10,4429836,72871992";
var hq_str_s_sh000300="沪深300,4055.28,-20.81,-0.51,1488803,37509770";
var hq_str_s_sz399006="创业板指,2465.36,-18.94,-0.76,28845468,16491573";
var hq_str_gds_AU9999="790.49,0,788.51,788.60,791.00,776.02,15:06:09,773.80,779.00,359542,50.00,15.00,2026-12-03,黄金99";)text";
    assert(panel::parse_market_api_json(market, data));
    assert(data.indices[0].value == 3664.02);
    assert(data.indices[1].change_percent == -0.51);
    assert(data.indices[2].change_percent == -0.76);
    assert(data.gold_price == 790.49 && data.gold_valid);
    assert(data.gold_change > 16.689 && data.gold_change < 16.691);
    assert(data.indices_valid[0] && data.indices_valid[1] && data.indices_valid[2]);
    assert(!panel::parse_market_api_json("", data));
    assert(!panel::parse_market_api_json("var hq_str_s_sh000001=\"bad\";", data));

    const char *breadth = R"json({"data":{"fenbu":[{"-1":71},{"-10":2},{"0":12},{"1":114},{"10":1332},{"11":417}]}})json";
    assert(panel::parse_breadth_api_json(breadth, data));
    assert(data.stocks_up == 1863 && data.stocks_down == 73 && data.breadth_valid);
    assert(!panel::parse_breadth_api_json("{\"data\":{}}", data));

    const std::time_t now = 1764259200;  // 2025-11-27 16:00:00 UTC
    const char *kimi = R"json({
      "usage":{"used":15,"limit":100,"resetTime":"2025-11-30T16:00:00Z"},
      "limits":[
        {"window":{"duration":5,"timeUnit":"TIME_UNIT_HOUR"},
         "detail":{"used":"32","limit":"100","resetTime":"2025-11-27T18:14:00Z"}},
        {"window":{"duration":1,"timeUnit":"TIME_UNIT_WEEK"},
         "detail":{"used":50,"limit":200,"resetTime":"2025-11-28T00:00:00+08:00"}}
      ]
    })json";
    assert(panel::parse_kimi_api_json(kimi, now, 0, data));
    assert(data.kimi[0].interval.percent == 68 && data.kimi[0].interval.valid);
    assert(data.kimi[0].interval.reset_seconds == 8040);
    assert(data.kimi[0].weekly.percent == 75);  // Later explicit week row replaces summary.
    assert(data.kimi[0].weekly.reset_seconds == 0);  // +08:00 equals current UTC time.
    assert(!data.kimi[1].interval.valid);  // Other account remains untouched.
    assert(!panel::parse_kimi_api_json("{\"usage\":{\"used\":1}}", now, 1, data));
    assert(!panel::parse_kimi_api_json(kimi, now, 2, data));

    // Kimi omits detail.used when a sliding-window quota has not been used.
    const char *kimi_unused_slide = R"json({
      "usage":{"used":"5","limit":"100","resetTime":"2025-11-30T16:00:00Z"},
      "limits":[
        {"window":{"duration":300,"timeUnit":"TIME_UNIT_MINUTE"},
         "detail":{"limit":"100","resetTime":"2025-11-27T17:57:00Z"}}
      ]
    })json";
    data.kimi[0].interval.valid = false;
    assert(panel::parse_kimi_api_json(kimi_unused_slide, now, 0, data));
    assert(data.kimi[0].interval.valid);
    assert(data.kimi[0].interval.percent == 100);
    assert(data.kimi[0].interval.reset_seconds == 7020);

    std::puts("provider_json tests passed");
    return 0;
}

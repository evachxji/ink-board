#include "dashboard.h"

#include <cstdio>
#include <cstring>
#include "fonts.h"
#include "panel_utils.h"
#include "provider_json.h"

namespace panel {
namespace {

using panel::FontKind;
using panel::TextAnchor;

void text(Canvas &c, int x, int y, const char *value, int size,
          bool numeric = false, TextAnchor anchor = TextAnchor::kLeft, bool black = true) {
    c.draw_text(x, y, value, size, numeric ? FontKind::kNumeric : FontKind::kChinese,
                anchor, black);
}

void box(Canvas &c, int x0, int y0, int x1, int y1, bool black = true) {
    c.fill_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, black);
}



void progress_bar(Canvas &c, int x, int y, int width, int height, int percent) {
    c.draw_rect(x, y, x + width - 1, y + height - 1);
    const int inner_width = width - 4;
    const int filled = inner_width * clamp_percent(percent) / 100;
    if (filled > 0) c.fill_rect(x + 2, y + 2, filled, height - 4);
}

void quota(Canvas &c, int label_y, const char *label, const Quota &value, bool weekly) {
    char caption[40];
    text(c, 264, label_y, label, 15);
    if (!weekly) text(c, 265, label_y, label, 15);
    if (value.valid && format_quota_caption(value.reset_seconds, value.percent, caption, sizeof(caption), weekly))
        text(c, 392, label_y - 1, caption, 15, true, TextAnchor::kRight);
    else
        text(c, 392, label_y - 1, "...", 15, true, TextAnchor::kRight);
    // The bar represents remaining capacity, not used capacity.
    progress_bar(c, 264, label_y + 17, 129, 13, value.valid ? value.percent : 0);
}


void breadth_bar(Canvas &c, const PanelData &data) {
    const int x0 = 8, y0 = 262, x1 = 246, y1 = 276;
    if (!data.breadth_valid) {
        c.draw_rect(x0, y0, x1, y1);
        return;
    }
    const int total = data.stocks_up + data.stocks_down;
    const int inner_width = x1 - x0 - 1;
    const int down_width = total > 0 ? inner_width * data.stocks_down / total : 0;
    const int down_end = x0 + down_width;

    // Reference-style bar: declining hatch on the left, advancing solid on the right.
    const int hatch_end = down_end + 4 < x1 ? down_end + 4 : x1 - 1;
    for (int start_x = x0 - 14; start_x < hatch_end; start_x += 7) {
        int hx0 = start_x > x0 + 1 ? start_x : x0 + 1;
        int hx1 = start_x + 14 < hatch_end ? start_x + 14 : hatch_end;
        int hy0 = y1 - 2 - (hx0 - start_x);
        int hy1 = y1 - 2 - (hx1 - start_x);
        if (hy0 <= y0 + 1) {
            hx0 += y0 + 2 - hy0;
            hy0 = y0 + 2;
        }
        if (hy1 <= y0 + 1) {
            hx1 -= y0 + 2 - hy1;
            hy1 = y0 + 2;
        }
        if (hx0 <= hx1) c.draw_line(hx0, hy0, hx1, hy1);
    }
    if (down_end + 1 < x1) {
        for (int y = y0 + 1; y <= y1 - 1; ++y) {
            int edge = down_end + 4 - (y - y0 - 1) * 6 / (y1 - y0 - 2);
            if (edge < x0 + 1) edge = x0 + 1;
            c.fill_rect(edge, y, x1 - edge, 1);
        }
    }
    c.draw_rect(x0, y0, x1, y1);
}

void chat_bar(Canvas &c, const PanelData &data) {
    if (!data.chat.visible) return;
    c.draw_rect(0, 216, 399, 299);
    c.fill_rect(1, 217, 398, 82, false);
    c.draw_line(1, 253, 398, 253);
    text(c, 8, 225, "我", 16);
    text(c, 8, 261, "小智", 16);
    c.draw_text_clipped(42, 225, 350, data.chat.user, 16);
    c.draw_text_clipped(42, 261, 350, data.chat.assistant, 16);
}

void memo_panel(Canvas &c, const PanelData &data) {
    char count[12];
    text(c, 264, 43, "待办", 16);
    std::snprintf(count, sizeof(count), "%d", data.memos.count());
    text(c, 392, 43, count, 16, true, TextAnchor::kRight);
    c.draw_line(264, 61, 392, 61);
    if (data.memos.count() == 0) {
        text(c, 264, 80, "暂无待办", 16);
        return;
    }
    for (int i = 0; i < data.memos.count(); ++i) {
        const auto &entry = data.memos.at(i);
        const std::string row = entry.time.empty() ? "· " + entry.content
                                                   : entry.time + " " + entry.content;
        c.draw_text_clipped(264, 70 + i * 22, 128, row.c_str(), 16);
    }
}


}  // namespace

void render_dashboard(Canvas &c, const PanelData &data) {
    c.clear();
    char value[96];

    char hour[3], minute[3];
    if (data.clock_valid) {
        std::snprintf(hour, sizeof(hour), "%02d", data.hour);
        std::snprintf(minute, sizeof(minute), "%02d", data.minute);
    } else {
        std::snprintf(hour, sizeof(hour), "--");
        std::snprintf(minute, sizeof(minute), "--");
    }
    text(c, 8, 3, hour, 27);
    const int colon_x = 8 + c.text_width(hour, 27, FontKind::kChinese);
    text(c, colon_x, 0, ":", 27);  // Colon glyph sits 3px below the digits by default.
    const int minute_x = colon_x + c.text_width(":", 27, FontKind::kChinese);
    text(c, minute_x, 3, minute, 27);
    if (data.clock_valid) {
        static const char *weekdays[] = {"日", "一", "二", "三", "四", "五", "六"};
        const int weekday = data.weekday >= 0 && data.weekday <= 6 ? data.weekday : 0;
        std::snprintf(value, sizeof(value), "%d月%d日 星期%s", data.month, data.day, weekdays[weekday]);
    } else {
        std::snprintf(value, sizeof(value), "--月--日 星期-");
    }
    text(c, 100, 7, value, 20);

    // Reference weather UI: 115x28 capsule, 24px icons and Alibaba PuHui 16.
    c.draw_bitmap(277, 4, kStatusCapsuleWidth, kStatusCapsuleHeight,
                  kStatusCapsuleStride, kStatusCapsulePixels);
    const int bars = data.wifi_strength < 0 ? 0 : (data.wifi_strength > 4 ? 4 : data.wifi_strength);
    const uint8_t *wifi_pixels = bars == 0 ? kWifiOffPixels : (bars <= 2 ? kWifiLowPixels : kWifiPixels);
    c.draw_bitmap(295, 6, kWifiWidth, kWifiHeight, kWifiStride, wifi_pixels);
    if (data.battery_percent >= 0) {
        const int percent = data.battery_percent > 100 ? 100 : data.battery_percent;
        const uint8_t *battery_pixels = percent < 20 ? kBatteryLowPixels :
                                        (percent < 60 ? kBatteryMediumPixels : kBatteryFullPixels);
        c.draw_bitmap(324, 6, 24, 24, 3, battery_pixels);
        std::snprintf(value, sizeof(value), "%d%%", percent);
    } else {
        c.draw_bitmap(324, 6, 24, 24, 3, kBatteryLowPixels);
        std::snprintf(value, sizeof(value), "--%%");
    }
    text(c, 383, 9, value, 16, true, TextAnchor::kRight);
    text(c, 384, 9, value, 16, true, TextAnchor::kRight);
    box(c, 8, 34, 392, 35);
    c.draw_line(254, 42, 254, 293);

    // Center the combined weather/gold group inside the top-left panel.
    if (data.weather_valid)
        c.draw_bitmap(15, 54, kWeatherWidth, kWeatherHeight, kWeatherStride,
                      kWeatherPixels[weather_icon_index(data.weather_code)]);
    else
        text(c, 41, 64, "...", 20, true, TextAnchor::kMiddle);
    if (data.sensor_valid) std::snprintf(value, sizeof(value), "%d°", data.temperature);
    else std::snprintf(value, sizeof(value), "--°");
    text(c, 69, 62, value, 20, true);
    c.draw_line(95, 98, 120, 62, 3);
    if (data.sensor_valid) std::snprintf(value, sizeof(value), "%d%%", data.humidity);
    else std::snprintf(value, sizeof(value), "--%%");
    text(c, 109, 82, value, 20, true);

    // Gold shares the same row and shows only its title and price.
    text(c, 157, 58, "实时金价", 20);
    if (data.gold_valid) {
        std::snprintf(value, sizeof(value), "%.2f", data.gold_price);
        text(c, 157, 82, value, 24, true);
    } else {
        text(c, 196, 82, "...", 24, true, TextAnchor::kMiddle);
    }

    if (data.right_mode == RightMode::kMemo) {
        memo_panel(c, data);
    } else {
        text(c, 264, 43, "KIMI 01", 15, true);
        quota(c, 69, "Slide", data.kimi[0].interval, false);
        quota(c, 119, "Week", data.kimi[0].weekly, true);
        c.draw_line(264, 165, 392, 165);
        text(c, 264, 174, "KIMI 02", 15, true);
        quota(c, 200, "Slide", data.kimi[1].interval, false);
        quota(c, 250, "Week", data.kimi[1].weekly, true);
    }

    // Three large index columns, followed by decline-left/advance-right breadth.
    box(c, 8, 118, 246, 119);
    const int index_center_x[] = {46, 124, 206};
    for (int i = 0; i < 3; ++i) {
        text(c, index_center_x[i], 130, data.indices[i].name, 18,
             false, TextAnchor::kMiddle);
        if (data.indices_valid[i]) {
            std::snprintf(value, sizeof(value), "%.2f", data.indices[i].value);
            text(c, index_center_x[i], 160, value, 18, true, TextAnchor::kMiddle);
            const char *arrow = data.indices[i].change_percent > 0 ? "↑" :
                                (data.indices[i].change_percent < 0 ? "↓" : "");
            std::snprintf(value, sizeof(value), "%+.2f%%%s", data.indices[i].change_percent, arrow);
            text(c, index_center_x[i], 190, value, 18, true, TextAnchor::kMiddle);
        } else {
            text(c, index_center_x[i], 160, "...", 18, true, TextAnchor::kMiddle);
            text(c, index_center_x[i], 190, "...", 18, true, TextAnchor::kMiddle);
        }
    }
    c.draw_line(84, 126, 84, 204);
    c.draw_line(164, 126, 164, 204);
    c.draw_line(8, 211, 246, 211);
    if (data.breadth_valid) std::snprintf(value, sizeof(value), "跌%d", data.stocks_down);
    else std::strcpy(value, "跌...");
    text(c, 8, 227, value, 18);
    if (data.breadth_valid) std::snprintf(value, sizeof(value), "涨%d", data.stocks_up);
    else std::strcpy(value, "涨...");
    text(c, 246, 227, value, 18, false, TextAnchor::kRight);
    breadth_bar(c, data);
    chat_bar(c, data);
}


}  // namespace panel


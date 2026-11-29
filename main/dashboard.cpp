#include "dashboard.h"

#include "chat_avatar.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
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

void music_bar(Canvas &c, const MusicData &music) {
    const int x = 96, y = 4, width = 165, height = 28;
    const int cap = height / 2;
    for (int yy = 0; yy < height; ++yy) {
        for (int xx = 0; xx < width; ++xx) {
            const int source_x = xx < cap ? xx :
                                 (xx >= width - cap ? kStatusCapsuleWidth - width + xx :
                                  kStatusCapsuleWidth / 2);
            if (kStatusCapsulePixels[yy * kStatusCapsuleStride + source_x / 8] &
                (0x80 >> (source_x % 8)))
                c.set_pixel(x + xx, y + yy);
        }
    }

    const int text_x = x + cap, text_width = width - cap * 2;
    const int label_width = c.text_width(music.label, 16, FontKind::kChinese);
    if (label_width <= text_width) {
        c.draw_text_clipped(text_x + (text_width - label_width) / 2, 10,
                            text_width, music.label, 16);
        return;
    }
    const int period = label_width + 24;
    const int offset = static_cast<int>(music.scroll_offset % period);
    c.draw_text_scrolled(text_x, 10, text_width, music.label, 16, -offset);
    c.draw_text_scrolled(text_x, 10, text_width, music.label, 16, period - offset);
}

void fill_rounded(Canvas &c, int x, int y, int width, int height, int radius,
                  bool black = true) {
    for (int yy = 0; yy < height; ++yy) {
        const int dy = yy < radius ? radius - yy :
                       (yy >= height - radius ? yy - (height - radius - 1) : 0);
        int inset = 0;
        if (dy > 0) {
            inset = radius;
            for (int dx = radius; dx >= 0; --dx) {
                if (dx * dx + dy * dy <= radius * radius) {
                    inset = radius - dx;
                    break;
                }
            }
        }
        c.fill_rect(x + inset, y + yy, width - inset * 2, 1, black);
    }
}

int chat_utf8_size(const char *text) {
    const unsigned char first = static_cast<unsigned char>(text[0]);
    int length = 1;
    if ((first & 0xe0) == 0xc0) length = 2;
    else if ((first & 0xf0) == 0xe0) length = 3;
    else if ((first & 0xf8) == 0xf0) length = 4;
    for (int i = 1; i < length; ++i)
        if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) return 1;
    return length;
}

std::vector<std::string> chat_lines(Canvas &c, const char *message, int max_width) {
    std::vector<std::string> lines;
    std::string line;
    const char *cursor = message;
    while (*cursor && lines.size() < 5) {
        const int length = chat_utf8_size(cursor);
        std::string candidate = line;
        candidate.append(cursor, length);
        if (!line.empty() && c.text_width(candidate.c_str(), 16, FontKind::kChinese) > max_width) {
            lines.push_back(line);
            line.assign(cursor, length);
        } else {
            line.swap(candidate);
        }
        cursor += length;
    }
    if (!line.empty() && lines.size() < 5) lines.push_back(line);
    return lines;
}

void chat_face(Canvas &c) {
    c.draw_bitmap(43, 191, kChatAvatarWidth, kChatAvatarHeight,
                  kChatAvatarStride, kChatAvatarPixels);
}

void chat_bar(Canvas &c, const PanelData &data) {
    if (!data.chat.visible) return;

    // Reference AI card, widened to 90% of the 400px screen: 360x122.
    fill_rounded(c, kChatBubbleX0, kChatBubbleY0,
                 kChatBubbleX1 - kChatBubbleX0 + 1, kChatBubbleY1 - kChatBubbleY0 + 1, 15);
    fill_rounded(c, 22, 172, 356, 118, 13, false);
    fill_rounded(c, 27, 177, 346, 108, 10);
    fill_rounded(c, 29, 179, 342, 104, 8, false);

    chat_face(c);
    const char *caption = data.chat.role == ChatRole::kUser ? "倾听" :
                          (data.chat.role == ChatRole::kAssistant ? "说话" : "待命");
    text(c, 67, 251, caption, 16, false, TextAnchor::kMiddle);
    c.fill_rect(105, 185, 2, 92);

    const char *message = data.chat.role == ChatRole::kUser ? data.chat.user : data.chat.assistant;
    const std::vector<std::string> lines = chat_lines(c, message, 260);
    const int line_height = 19;
    const int text_height = lines.empty() ? 0 : static_cast<int>(lines.size()) * line_height - 3;
    int y = 179 + (104 - text_height) / 2;
    for (const std::string &line : lines) {
        c.draw_text_clipped(111, y, 260, line.c_str(), 16);
        y += line_height;
    }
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
    if (data.music.playing) music_bar(c, data.music);
    else text(c, 100, 7, value, 20);

    // 125x28 单像素胶囊：24px AI / WiFi 并排；音乐胶囊右缘同步缩到 260。
    c.draw_bitmap(267, 4, kStatusCapsuleWidth, kStatusCapsuleHeight,
                  kStatusCapsuleStride, kStatusCapsulePixels);
    c.draw_bitmap(270, 6, kAiWidth, kAiHeight, kAiStride,
                  data.ai_enabled ? kAiPixels : kAiOffPixels);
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

    // Center the three-line gold group inside the top-left panel.
    text(c, 157, 47, "实时金价", 20);
    if (data.gold_valid) {
        std::snprintf(value, sizeof(value), "%.2f", data.gold_price);
        text(c, 157, 71, value, 24, true);
        const char *arrow = data.gold_change > 0 ? "↑" :
                            (data.gold_change < 0 ? "↓" : "");
        std::snprintf(value, sizeof(value), "%+.2f %s", data.gold_change, arrow);
        text(c, 157, 97, value, 18, true);
    } else {
        text(c, 196, 71, "...", 24, true, TextAnchor::kMiddle);
        text(c, 196, 97, "...", 18, true, TextAnchor::kMiddle);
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


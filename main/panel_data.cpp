#include "panel_data.h"
#include <cstdio>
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
    data.ai_enabled = true;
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

void set_chat_message(PanelData &data, ChatRole role, const char *content) {
    if (!content || !content[0]) return;
    char *target = role == ChatRole::kUser ? data.chat.user : data.chat.assistant;
    std::strncpy(target, content, sizeof(data.chat.user) - 1);
    target[sizeof(data.chat.user) - 1] = '\0';
    data.chat.role = role;
    data.chat.visible = true;
}

void clear_chat_messages(PanelData &data) {
    data.chat = {};
}

bool set_music_track(PanelData &data, const char *artist, const char *title, bool playing) {
    char label[sizeof(data.music.label)] = {};
    if (playing) {
        const char *safe_artist = artist ? artist : "";
        const char *safe_title = title ? title : "";
        if (safe_artist[0] && safe_title[0])
            std::snprintf(label, sizeof(label), "%s - %s", safe_artist, safe_title);
        else if (safe_artist[0] || safe_title[0])
            std::snprintf(label, sizeof(label), "%s%s", safe_artist, safe_title);
        else
            std::snprintf(label, sizeof(label), "未知歌曲");
    }
    if (data.music.playing == playing && std::strcmp(data.music.label, label) == 0)
        return false;
    data.music.playing = playing;
    std::strncpy(data.music.label, label, sizeof(data.music.label) - 1);
    data.music.label[sizeof(data.music.label) - 1] = '\0';
    data.music.scroll_offset = 0;
    return true;
}

void toggle_right_mode(PanelData &data) {
    data.right_mode = data.right_mode == RightMode::kKimi ? RightMode::kMemo : RightMode::kKimi;
}

}  // namespace panel

#pragma once

#include <cstdint>
#include <ctime>
#include "memo.h"

namespace panel {

struct Quota {
    int percent;
    uint32_t reset_seconds;
    bool valid;
};

struct KimiAccount {
    Quota interval;
    Quota weekly;
};

struct IndexQuote {
    char name[16];
    double value;
    double change_percent;
};

enum class ChatRole { kUser, kAssistant, kSystem };
enum class RightMode { kKimi, kMemo };

struct ChatData {
    bool visible;
    char user[384];
    char assistant[384];
};

struct PanelData {
    bool clock_valid;
    int year, month, day, hour, minute, weekday;
    int wifi_strength;
    int battery_percent;
    bool sensor_valid;
    int temperature;
    int humidity;
    int weather_code;
    bool weather_valid;
    double gold_price;
    bool gold_valid;
    IndexQuote indices[3];
    bool indices_valid[3];
    int stocks_up, stocks_down;
    bool breadth_valid;
    KimiAccount kimi[2];
    ChatData chat;
    RightMode right_mode;
    memo::MemoList memos;
};

PanelData demo_panel_data();
void clear_network_data(PanelData &data);
void tick_panel(PanelData &data, uint32_t elapsed_seconds);
void set_panel_clock(PanelData &data, const std::tm &now);
void set_chat_message(PanelData &data, ChatRole role, const char *content);
void clear_chat_messages(PanelData &data);
void toggle_right_mode(PanelData &data);

}  // namespace panel

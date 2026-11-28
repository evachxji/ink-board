#pragma once

#include "panel_data.h"
#include <string>

void xiaozhi_ui_set_chat_message(panel::ChatRole role, const char *content);
void xiaozhi_ui_clear_chat_messages();
std::string xiaozhi_ui_memo_add(const std::string &content, const std::string &time,
                                const std::string &date = "");
// 当前本地日期时间，供 AI 换算"明天"等相对日期。
std::string xiaozhi_ui_memo_now();
std::string xiaozhi_ui_memo_list();
std::string xiaozhi_ui_memo_done(int index);
std::string xiaozhi_ui_memo_clear();

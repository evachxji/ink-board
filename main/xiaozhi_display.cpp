#include "xiaozhi_display.h"

#include "application.h"
#include "xiaozhi_ui.h"

InkBoardDisplay::InkBoardDisplay() {
    width_ = 400;
    height_ = 300;
}

void InkBoardDisplay::SetStatus(const char *status) {
    const DeviceState state = Application::GetInstance().GetDeviceState();
    if (state == kDeviceStateIdle || state == kDeviceStateUnknown) {
        xiaozhi_ui_clear_chat_messages();
        return;
    }
    xiaozhi_ui_set_chat_message(panel::ChatRole::kSystem, status);
}

void InkBoardDisplay::ShowNotification(const char *notification, int) {
    const DeviceState state = Application::GetInstance().GetDeviceState();
    if (state != kDeviceStateStarting && state != kDeviceStateIdle)
        xiaozhi_ui_set_chat_message(panel::ChatRole::kSystem, notification);
}

void InkBoardDisplay::SetEmotion(const char *) {
}

void InkBoardDisplay::SetChatMessage(const char *role, const char *content) {
    if (!role || !content || !content[0]) return;
    panel::ChatRole chat_role = panel::ChatRole::kSystem;
    if (strcmp(role, "user") == 0) chat_role = panel::ChatRole::kUser;
    else if (strcmp(role, "assistant") == 0) chat_role = panel::ChatRole::kAssistant;
    else {
        const DeviceState state = Application::GetInstance().GetDeviceState();
        if (state == kDeviceStateStarting || state == kDeviceStateIdle) return;
    }
    xiaozhi_ui_set_chat_message(chat_role, content);
}

void InkBoardDisplay::ClearChatMessages() {
    xiaozhi_ui_clear_chat_messages();
}

bool InkBoardDisplay::Lock(int) {
    return true;
}

void InkBoardDisplay::Unlock() {
}

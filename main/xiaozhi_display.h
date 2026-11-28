#pragma once

#include "display.h"

class InkBoardDisplay : public Display {
public:
    InkBoardDisplay();
    void SetStatus(const char *status) override;
    void ShowNotification(const char *notification, int duration_ms = 3000) override;
    void SetEmotion(const char *emotion) override;
    void SetChatMessage(const char *role, const char *content) override;
    void ClearChatMessages() override;

private:
    bool Lock(int timeout_ms = 0) override;
    void Unlock() override;
};

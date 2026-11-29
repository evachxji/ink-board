#pragma once
#include "canvas.h"
#include "panel_data.h"

namespace panel {

constexpr int kChatBubbleX0 = 20;
constexpr int kChatBubbleY0 = 170;
constexpr int kChatBubbleX1 = 379;
constexpr int kChatBubbleY1 = 291;

void render_dashboard(Canvas &canvas, const PanelData &data);
}

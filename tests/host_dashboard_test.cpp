#include <cassert>
#include <cstdio>
#include <ctime>
#include "canvas.h"
#include "fonts.h"
#include "dashboard.h"
#include "panel_data.h"

void expect_centered_text(const panel::Canvas &actual, int x0, int x1, int center_x, int y,
                          const char *value, panel::FontKind kind) {
    panel::Canvas expected;
    expected.draw_text(center_x, y, value, 18, kind, panel::TextAnchor::kMiddle);
    for (int yy = y; yy < y + 20; ++yy)
        for (int xx = x0; xx <= x1; ++xx)
            assert(actual.pixel(xx, yy) == expected.pixel(xx, yy));
}

void use_live_demo(panel::PanelData &data) {
    data.wifi_strength = 4;
    data.weather_valid = true;
    data.weather_code = 0;
    data.gold_valid = true;
    data.gold_price = 946.80;
    data.gold_change = 4.28;
    const double points[] = {3876.42, 4612.38, 3056.18};
    const double changes[] = {0.42, 0.68, -0.21};
    for (int i = 0; i < 3; ++i) {
        data.indices[i].value = points[i];
        data.indices[i].change_percent = changes[i];
        data.indices_valid[i] = true;
    }
    data.stocks_up = 3482;
    data.stocks_down = 1786;
    data.breadth_valid = true;
    data.kimi[0].interval = {68, 8040, true};
    data.kimi[0].weekly = {85, 265500, true};
    data.kimi[1].interval = {42, 2880, true};
    data.kimi[1].weekly = {63, 435960, true};
}

int main() {
    panel::Canvas canvas;
    assert(panel::Canvas::kWidth == 400);
    assert(panel::Canvas::kHeight == 300);
    assert(canvas.data().size() == 15000);
    const std::size_t initial_black = canvas.black_count();
    canvas.set_pixel(-1, 0, true);
    canvas.set_pixel(400, 299, true);
    canvas.fill_rect(-4, -4, 9, 9, true);
    assert(canvas.black_count() > initial_black);

    const panel::BitmapFont *cn12 = panel::find_font(12, false);
    assert(cn12 && panel::find_glyph(cn12, 'W') && panel::find_glyph(cn12, 'I'));
    assert(panel::find_font(27, false) && panel::find_font(20, false));
    assert(panel::find_font(16, false) && panel::find_font(20, true));
    const panel::BitmapFont *num18 = panel::find_font(18, true);
    assert(num18 && panel::find_font(24, true));
    assert(panel::find_glyph(num18, '+') && panel::find_glyph(num18, '.'));
    assert(panel::find_glyph(num18, 0x2191) && panel::find_glyph(num18, 0x2193));
    const panel::BitmapFont *status_font = panel::find_font(16, true);
    assert(status_font);
    const panel::Glyph *status_9 = panel::find_glyph(status_font, '9');
    const panel::Glyph *status_percent = panel::find_glyph(status_font, '%');
    assert(status_9 && status_9->advance == 9 && status_9->width == 7 && status_9->height == 11);
    assert(status_percent && status_percent->advance == 13 && status_percent->width == 11);
    assert(panel::kStatusCapsuleWidth == 125 && panel::kStatusCapsuleHeight == 28);
    assert(panel::kAiWidth == 24 && panel::kAiHeight == 24 && panel::kAiStride == 3);
    assert(panel::kWifiWidth == 24 && panel::kWifiHeight == 24 && panel::kWifiStride == 3);
    const panel::BitmapFont *cn18 = panel::find_font(18, false);
    assert(cn18 && panel::find_glyph(cn18, 0x6caa) && panel::find_glyph(cn18, 0x521b));  // 沪 创
    assert(panel::find_glyph(panel::find_font(18, false), 0x80a1));  // 股
    canvas.clear();
    canvas.draw_text(0, 0, "多云", 18, panel::FontKind::kChinese);
    assert(canvas.black_count() > 0);

    canvas.clear();
    panel::PanelData demo = panel::demo_panel_data();
    use_live_demo(demo);
    std::tm now = {};
    now.tm_year = 126; now.tm_mon = 10; now.tm_mday = 27;
    now.tm_hour = 14; now.tm_min = 26; now.tm_wday = 5;
    panel::set_panel_clock(demo, now);
    panel::render_dashboard(canvas, demo);
    assert(!canvas.pixel(0, 0));
    assert(!canvas.pixel(399, 0));
    assert(!canvas.pixel(0, 299));
    assert(!canvas.pixel(399, 299));
    assert(canvas.pixel(8, 34));
    assert(canvas.pixel(254, 42));
    assert(canvas.pixel(267, 18));  // 125x28, radius-14 reference capsule
    assert(!canvas.pixel(268, 18));  // 左扩部分与原轮廓同为 1px，不得加粗。
    assert(!canvas.pixel(267, 4) && !canvas.pixel(391, 4));
    assert(canvas.pixel(303, 10));  // exact ui_img_wifi bitmap at (295, 6)
    assert(canvas.pixel(326, 11) && canvas.pixel(329, 15) && canvas.pixel(345, 15));
    assert(canvas.black_count() > 7000);
    // Declining hatch must stay inside the bar instead of leaking above its top edge.
    for (int y = 250; y < 262; ++y)
        for (int x = 8; x <= 88; ++x)
            assert(!canvas.pixel(x, y));
    // Keep one clean diagonal boundary; the advancing side has no extra separators.
    assert(!canvas.pixel(91, 263) && canvas.pixel(92, 263));
    assert(!canvas.pixel(85, 275) && canvas.pixel(86, 275));
    for (int y = 263; y <= 275; ++y)
        for (int x = 97; x <= 245; ++x)
            assert(canvas.pixel(x, y));
    demo.wifi_strength = 0;
    panel::render_dashboard(canvas, demo);
    assert(canvas.pixel(296, 7));  // exact ui_img_wifi_off bitmap
    demo.wifi_strength = 4;
    panel::render_dashboard(canvas, demo);
    assert(!canvas.pixel(296, 7));
    demo.battery_percent = 50;
    panel::render_dashboard(canvas, demo);
    assert(canvas.pixel(329, 15) && canvas.pixel(333, 15));
    assert(!canvas.pixel(337, 15));  // medium battery has two cells
    demo.battery_percent = 10;
    panel::render_dashboard(canvas, demo);
    assert(canvas.pixel(329, 15));
    assert(!canvas.pixel(333, 15) && !canvas.pixel(337, 15));  // low battery has one cell
    demo.wifi_strength = 4;
    demo.battery_percent = 93;
    panel::render_dashboard(canvas, demo);
    int group_left = 247, group_top = 118, group_right = -1, group_bottom = -1;
    for (int y = 36; y < 118; ++y) {
        for (int x = 8; x <= 246; ++x) {
            if (!canvas.pixel(x, y)) continue;
            if (x < group_left) group_left = x;
            if (x > group_right) group_right = x;
            if (y < group_top) group_top = y;
            if (y > group_bottom) group_bottom = y;
        }
    }
    assert(group_left + group_right >= 253 && group_left + group_right <= 255);
    assert(group_top + group_bottom >= 158 && group_top + group_bottom <= 160);
    panel::Canvas gold_text;
    gold_text.draw_text(157, 47, "实时金价", 20, panel::FontKind::kChinese);
    gold_text.draw_text(157, 71, "946.80", 24, panel::FontKind::kNumeric);
    gold_text.draw_text(157, 97, "+4.28 ↑", 18, panel::FontKind::kNumeric);
    for (int y = 42; y < 118; ++y)
        for (int x = 150; x <= 246; ++x)
            assert(canvas.pixel(x, y) == gold_text.pixel(x, y));
    int gold_top = 118, gold_bottom = -1;
    for (int y = 42; y < 118; ++y) {
        for (int x = 150; x <= 246; ++x) {
            if (!canvas.pixel(x, y)) continue;
            if (y < gold_top) gold_top = y;
            if (y > gold_bottom) gold_bottom = y;
        }
    }
    assert(gold_top + gold_bottom >= 157 && gold_top + gold_bottom <= 161);
    assert(canvas.pixel(95, 98) && canvas.pixel(120, 62));
    panel::Canvas bold_text;
    bold_text.draw_text(383, 9, "93%", 16, panel::FontKind::kNumeric, panel::TextAnchor::kRight);
    bold_text.draw_text(384, 9, "93%", 16, panel::FontKind::kNumeric, panel::TextAnchor::kRight);
    for (int y = 9; y < 26; ++y)
        for (int x = 350; x <= 384; ++x)
            assert(canvas.pixel(x, y) == bold_text.pixel(x, y));
    bold_text.clear();
    bold_text.draw_text(264, 69, "Slide", 15);
    bold_text.draw_text(265, 69, "Slide", 15);
    for (int y = 69; y < 86; ++y)
        for (int x = 264; x <= 312; ++x)
            assert(canvas.pixel(x, y) == bold_text.pixel(x, y));
    assert(canvas.pixel(84, 130) && canvas.pixel(164, 130));
    assert(canvas.pixel(100, 211));
    const int centers[] = {46, 124, 206};
    const int cell_left[] = {9, 85, 165};
    const int cell_right[] = {83, 163, 246};
    const char *points[] = {"3876.42", "4612.38", "3056.18"};
    const char *changes[] = {"+0.42%↑", "+0.68%↑", "-0.21%↓"};
    for (int i = 0; i < 3; ++i) {
        expect_centered_text(canvas, cell_left[i], cell_right[i], centers[i], 130,
                             demo.indices[i].name, panel::FontKind::kChinese);
        expect_centered_text(canvas, cell_left[i], cell_right[i], centers[i], 160,
                             points[i], panel::FontKind::kNumeric);
        expect_centered_text(canvas, cell_left[i], cell_right[i], centers[i], 190,
                             changes[i], panel::FontKind::kNumeric);
    }
    assert(canvas.save_pbm("tests/dashboard_gold_host.pbm"));
    panel::clear_network_data(demo);
    demo.wifi_strength = 0;
    panel::render_dashboard(canvas, demo);
    gold_text.clear();
    gold_text.draw_text(157, 47, "实时金价", 20, panel::FontKind::kChinese);
    gold_text.draw_text(196, 71, "...", 24, panel::FontKind::kNumeric, panel::TextAnchor::kMiddle);
    gold_text.draw_text(196, 97, "...", 18, panel::FontKind::kNumeric, panel::TextAnchor::kMiddle);
    for (int y = 42; y < 118; ++y)
        for (int x = 150; x <= 246; ++x)
            assert(canvas.pixel(x, y) == gold_text.pixel(x, y));
    for (int i = 0; i < 3; ++i) {
        expect_centered_text(canvas, cell_left[i], cell_right[i], centers[i], 160,
                             "...", panel::FontKind::kNumeric);
        expect_centered_text(canvas, cell_left[i], cell_right[i], centers[i], 190,
                             "...", panel::FontKind::kNumeric);
    }
    for (int y = 263; y <= 275; ++y)
        for (int x = 97; x <= 245; ++x)
            assert(!canvas.pixel(x, y));  // No fabricated advancing bar while offline.

    panel::Canvas idle_canvas = canvas;
    assert(demo.ai_enabled);
    demo.ai_enabled = false;
    panel::Canvas ai_off_canvas;
    panel::render_dashboard(ai_off_canvas, demo);
    assert(ai_off_canvas.data() != idle_canvas.data());
    // AI 斜杠与 WiFi 关闭图标共用相同的 2-3px 位图掩码，不是单独 1px 细线。
    assert(ai_off_canvas.pixel(271, 7) && ai_off_canvas.pixel(272, 7));
    assert(ai_off_canvas.pixel(271, 8) && ai_off_canvas.pixel(272, 8) && ai_off_canvas.pixel(273, 8));
    assert(ai_off_canvas.pixel(291, 27) && ai_off_canvas.pixel(292, 27));
    for (int y = 0; y < 300; ++y)
        for (int x = 0; x < 400; ++x)
            if (x < 270 || x > 293 || y < 6 || y > 29)
                assert(ai_off_canvas.pixel(x, y) == idle_canvas.pixel(x, y));
    assert(ai_off_canvas.save_pbm("tests/dashboard_ai_off_host.pbm"));
    demo.ai_enabled = true;
    assert(!demo.music.playing);
    assert(panel::set_music_track(demo, "周杰伦", "晴天", true));
    assert(demo.music.playing);
    assert(!panel::set_music_track(demo, "周杰伦", "晴天", true));
    panel::Canvas music_short;
    panel::render_dashboard(music_short, demo);
    assert(music_short.pixel(96, 18) && music_short.pixel(184, 4));
    assert(!music_short.pixel(96, 4) && !music_short.pixel(260, 4));
    for (int y = 0; y < 300; ++y)
        for (int x = 0; x < 400; ++x)
            if (x < 96 || x > 260 || y < 4 || y > 31)
                assert(music_short.pixel(x, y) == idle_canvas.pixel(x, y));
    demo.music.scroll_offset = 23;
    panel::render_dashboard(canvas, demo);
    assert(canvas.data() == music_short.data());  // Short labels stay centered, never scroll.

    assert(panel::set_music_track(demo, "陶喆", "普通朋友（Soul Power Live）", true));
    assert(demo.music.scroll_offset == 0);
    panel::Canvas music_start;
    panel::render_dashboard(music_start, demo);
    demo.music.scroll_offset = 32;
    panel::render_dashboard(canvas, demo);
    assert(canvas.data() != music_start.data());
    panel::Canvas left_scrolled_text;
    const char *long_label = "陶喆 - 普通朋友（Soul Power Live）";
    const int period = canvas.text_width(long_label, 16, panel::FontKind::kChinese) + 24;
    left_scrolled_text.draw_text_scrolled(110, 10, 137, long_label, 16, -32);
    left_scrolled_text.draw_text_scrolled(110, 10, 137, long_label, 16, period - 32);
    for (int y = 10; y <= 27; ++y)
        for (int x = 110; x <= 246; ++x)
            assert(canvas.pixel(x, y) == left_scrolled_text.pixel(x, y));
    for (int y = 0; y < 300; ++y)
        for (int x = 0; x < 400; ++x)
            if (x < 110 || x > 246 || y < 10 || y > 27)
                assert(canvas.pixel(x, y) == music_start.pixel(x, y));
    assert(music_start.save_pbm("tests/dashboard_music_host.pbm"));
    assert(panel::set_music_track(demo, "", "", false));
    assert(!demo.music.playing && !demo.music.label[0] && demo.music.scroll_offset == 0);
    panel::render_dashboard(canvas, demo);
    assert(canvas.data() == idle_canvas.data());

    assert(!demo.chat.visible);
    const panel::BitmapFont *chat_font = panel::find_font(16, false);
    assert(chat_font && panel::find_glyph(chat_font, 0x4f60));  // Arbitrary Chinese: 你
    assert(panel::find_glyph(chat_font, 0x597d));                // 好
    assert(panel::find_glyph(chat_font, 0xff0c));                // Full-width comma
    assert(panel::find_glyph(chat_font, 0x3002));                // Chinese full stop
    assert(panel::find_glyph(chat_font, 0x00b7));                // Memo bullet
    assert(panel::find_glyph(chat_font, 0x5586));                // 喆: GBK artist names outside GB2312
    assert(panel::find_glyph(chat_font, 0x30fb));                // Keep the GB2312 middle dot too

    panel::Canvas clipped;
    clipped.draw_text_clipped(0, 0, 32, "你好世界", 16);
    panel::Canvas two_glyphs;
    two_glyphs.draw_text(0, 0, "你好", 16);
    assert(clipped.data() == two_glyphs.data());

    panel::set_chat_message(demo, panel::ChatRole::kUser, "你好，今天天气怎么样？");
    panel::Canvas user_canvas;
    panel::render_dashboard(user_canvas, demo);
    panel::set_chat_message(demo, panel::ChatRole::kAssistant, "今天适合外出。");
    panel::render_dashboard(canvas, demo);
    panel::set_chat_message(demo, panel::ChatRole::kUser, "你好，今天天气怎么样？");
    panel::render_dashboard(canvas, demo);
    assert(canvas.data() == user_canvas.data());  // A new question replaces the previous reply.

    panel::set_chat_message(demo, panel::ChatRole::kAssistant,
                            "今天适合外出。这是一段用于验证超长中文回复会自动换行，并且不会画出双圆角对话气泡边界的测试内容。");
    assert(demo.chat.visible);
    assert(std::strcmp(demo.chat.user, "你好，今天天气怎么样？") == 0);
    panel::render_dashboard(canvas, demo);
    for (int y = 0; y < 300; ++y)
        for (int x = 0; x < 400; ++x)
            if (x < 20 || x > 379 || y < 170 || y > 291)
                assert(canvas.pixel(x, y) == idle_canvas.pixel(x, y));
    // 360x122 popup, centered with 20px side margins and an 8px bottom margin.
    assert(canvas.pixel(200, 170) && canvas.pixel(200, 171));
    assert(!canvas.pixel(200, 172));
    assert(canvas.pixel(20, 230) && canvas.pixel(21, 230));
    assert(!canvas.pixel(22, 230));
    // Inner rounded border and the divider between emotion and current message.
    assert(canvas.pixel(200, 177) && canvas.pixel(200, 178));
    assert(!canvas.pixel(200, 179));
    assert(canvas.pixel(22, 180));  // Outer border on a rounded shoulder.
    assert(!canvas.pixel(23, 180));
    assert(canvas.pixel(105, 190) && canvas.pixel(106, 190));
    assert(!canvas.pixel(107, 190));
    // Reference anime portrait: hair, two large eyes and the curved chin.
    assert(canvas.pixel(48, 196));
    assert(canvas.pixel(47, 208) && canvas.pixel(85, 208));
    assert(canvas.pixel(49, 233));
    assert(!canvas.pixel(43, 215));  // No hand-drawn circular face outline.
    // Rounded corners leave the underlying dashboard visible.
    assert(canvas.pixel(20, 170) == idle_canvas.pixel(20, 170));
    assert(canvas.pixel(379, 170) == idle_canvas.pixel(379, 170));
    assert(canvas.pixel(20, 291) == idle_canvas.pixel(20, 291));
    assert(canvas.pixel(379, 291) == idle_canvas.pixel(379, 291));
    assert(canvas.save_pbm("tests/dashboard_chat_host.pbm"));

    panel::clear_chat_messages(demo);
    assert(!demo.chat.visible && !demo.chat.user[0] && !demo.chat.assistant[0]);
    panel::render_dashboard(canvas, demo);
    assert(canvas.data() == idle_canvas.data());

    assert(demo.right_mode == panel::RightMode::kKimi);
    for (int i = 0; i < memo::kMaxItems; ++i)
        assert(demo.memos.add("事项" + std::to_string(i + 1), i == 0 ? "15:00" : "") == memo::MemoError::kNone);
    panel::toggle_right_mode(demo);
    assert(demo.right_mode == panel::RightMode::kMemo);
    panel::render_dashboard(canvas, demo);
    for (int y = 0; y < 300; ++y)
        for (int x = 0; x < 254; ++x)
            assert(canvas.pixel(x, y) == idle_canvas.pixel(x, y));
    for (int i = 0; i < memo::kMaxItems; ++i) {
        bool row_has_pixels = false;
        for (int y = 70 + i * 22; y < 70 + i * 22 + 16 && !row_has_pixels; ++y)
            for (int x = 264; x <= 392 && !row_has_pixels; ++x)
                row_has_pixels = canvas.pixel(x, y);
        assert(row_has_pixels);
    }
    assert(canvas.save_pbm("tests/dashboard_memo_host.pbm"));
    panel::toggle_right_mode(demo);
    assert(demo.right_mode == panel::RightMode::kKimi);
    panel::render_dashboard(canvas, demo);
    assert(canvas.data() == idle_canvas.data());
    assert(canvas.save_pbm("tests/dashboard_host.pbm"));
    std::printf("dashboard tests passed; black pixels=%u\n",
                static_cast<unsigned>(canvas.black_count()));
    return 0;
}



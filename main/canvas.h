#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace panel {

enum class FontKind { kChinese, kNumeric };
enum class TextAnchor { kLeft, kMiddle, kRight };

class Canvas {
public:
    enum {
        kWidth = 400,
        kHeight = 300,
        kStride = kWidth / 8,
        kBufferSize = kStride * kHeight
    };

    Canvas();

    void clear();
    bool pixel(int x, int y) const;
    void set_pixel(int x, int y, bool black = true);
    void fill_rect(int x, int y, int width, int height, bool black = true);
    void draw_rect(int x0, int y0, int x1, int y1, int thickness = 1, bool black = true);
    void draw_line(int x0, int y0, int x1, int y1, int thickness = 1, bool black = true);
    void fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, bool black = true);
    void draw_bitmap(int x, int y, int width, int height, int stride,
                     const uint8_t *pixels, bool black = true);
    int text_width(const char *text, int size, FontKind kind) const;
    int draw_text(int x, int y, const char *text, int size,
                  FontKind kind = FontKind::kChinese,
                  TextAnchor anchor = TextAnchor::kLeft, bool black = true);
    int draw_text_clipped(int x, int y, int max_width, const char *text, int size,
                          FontKind kind = FontKind::kChinese, bool black = true);
    void draw_text_scrolled(int x, int y, int max_width, const char *text, int size,
                            int x_offset, FontKind kind = FontKind::kChinese, bool black = true);

    std::size_t black_count() const;
    const std::array<uint8_t, kBufferSize> &data() const { return pixels_; }
    bool save_pbm(const char *path) const;

private:
    std::array<uint8_t, kBufferSize> pixels_;
};

}  // namespace panel

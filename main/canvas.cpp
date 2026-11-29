#include "canvas.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "fonts.h"

namespace panel {
namespace {

uint32_t next_utf8(const char *&text) {
    const unsigned char *s = reinterpret_cast<const unsigned char *>(text);
    if (*s == 0) return 0;
    uint32_t cp = *s;
    int length = 1;
    if ((cp & 0xe0) == 0xc0) { cp &= 0x1f; length = 2; }
    else if ((cp & 0xf0) == 0xe0) { cp &= 0x0f; length = 3; }
    else if ((cp & 0xf8) == 0xf0) { cp &= 0x07; length = 4; }
    for (int i = 1; i < length; ++i) {
        if ((s[i] & 0xc0) != 0x80) {
            ++text;
            return '?';
        }
        cp = (cp << 6) | (s[i] & 0x3f);
    }
    text += length;
    return cp;
}

int edge(int ax, int ay, int bx, int by, int px, int py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

}  // namespace

Canvas::Canvas() { clear(); }

void Canvas::clear() { pixels_.fill(0); }

bool Canvas::pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return false;
    return (pixels_[y * kStride + x / 8] & (0x80 >> (x % 8))) != 0;
}

void Canvas::set_pixel(int x, int y, bool black) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    uint8_t &value = pixels_[y * kStride + x / 8];
    const uint8_t mask = 0x80 >> (x % 8);
    if (black) value |= mask;
    else value &= ~mask;
}

void Canvas::fill_rect(int x, int y, int width, int height, bool black) {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min<int>(kWidth, x + width);
    const int y1 = std::min<int>(kHeight, y + height);
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) set_pixel(xx, yy, black);
}

void Canvas::draw_rect(int x0, int y0, int x1, int y1, int thickness, bool black) {
    fill_rect(x0, y0, x1 - x0 + 1, thickness, black);
    fill_rect(x0, y1 - thickness + 1, x1 - x0 + 1, thickness, black);
    fill_rect(x0, y0, thickness, y1 - y0 + 1, black);
    fill_rect(x1 - thickness + 1, y0, thickness, y1 - y0 + 1, black);
}

void Canvas::draw_line(int x0, int y0, int x1, int y1, int thickness, bool black) {
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        fill_rect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness, black);
        if (x0 == x1 && y0 == y1) break;
        const int twice = 2 * error;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}

void Canvas::fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, bool black) {
    const int min_x = std::max(0, std::min(x0, std::min(x1, x2)));
    const int max_x = std::min(kWidth - 1, std::max(x0, std::max(x1, x2)));
    const int min_y = std::max(0, std::min(y0, std::min(y1, y2)));
    const int max_y = std::min(kHeight - 1, std::max(y0, std::max(y1, y2)));
    const int area = edge(x0, y0, x1, y1, x2, y2);
    if (area == 0) return;
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            const int a = edge(x0, y0, x1, y1, x, y);
            const int b = edge(x1, y1, x2, y2, x, y);
            const int c = edge(x2, y2, x0, y0, x, y);
            if ((area > 0 && a >= 0 && b >= 0 && c >= 0) ||
                (area < 0 && a <= 0 && b <= 0 && c <= 0)) set_pixel(x, y, black);
        }
    }
}

void Canvas::draw_bitmap(int x, int y, int width, int height, int stride,
                         const uint8_t *pixels, bool black) {
    if (!pixels) return;
    for (int yy = 0; yy < height; ++yy) {
        for (int xx = 0; xx < width; ++xx) {
            if (pixels[yy * stride + xx / 8] & (0x80 >> (xx % 8)))
                set_pixel(x + xx, y + yy, black);
        }
    }
}

int Canvas::text_width(const char *text, int size, FontKind kind) const {
    const BitmapFont *font = find_font(size, kind == FontKind::kNumeric);
    if (!font || !text) return 0;
    int width = 0;
    const char *cursor = text;
    while (*cursor) {
        const uint32_t cp = next_utf8(cursor);
        const Glyph *glyph = find_glyph(font, cp);
        if (!glyph) glyph = find_glyph(font, '?');
        if (glyph) width += glyph->advance;
    }
    return width;
}

int Canvas::draw_text(int x, int y, const char *text, int size, FontKind kind,
                      TextAnchor anchor, bool black) {
    const BitmapFont *font = find_font(size, kind == FontKind::kNumeric);
    if (!font || !text) return 0;
    const int width = text_width(text, size, kind);
    int pen_x = x;
    if (anchor == TextAnchor::kRight) pen_x -= width;
    else if (anchor == TextAnchor::kMiddle) pen_x -= width / 2;
    const char *cursor = text;
    while (*cursor) {
        const uint32_t cp = next_utf8(cursor);
        const Glyph *glyph = find_glyph(font, cp);
        if (!glyph) glyph = find_glyph(font, '?');
        if (!glyph) continue;
        if (glyph->width && glyph->height) {
            draw_bitmap(pen_x + glyph->x_offset, y + glyph->y_offset,
                        glyph->width, glyph->height, glyph->stride,
                        kFontPixels + glyph->offset, black);
        }
        pen_x += glyph->advance;
    }
    return width;
}

int Canvas::draw_text_clipped(int x, int y, int max_width, const char *text, int size,
                              FontKind kind, bool black) {
    const BitmapFont *font = find_font(size, kind == FontKind::kNumeric);
    if (!font || !text || max_width <= 0) return 0;
    int pen_x = x;
    const char *cursor = text;
    while (*cursor) {
        const uint32_t cp = next_utf8(cursor);
        const Glyph *glyph = find_glyph(font, cp);
        if (!glyph) glyph = find_glyph(font, '?');
        if (!glyph) continue;
        if (pen_x + glyph->advance > x + max_width) break;
        if (glyph->width && glyph->height) {
            draw_bitmap(pen_x + glyph->x_offset, y + glyph->y_offset,
                        glyph->width, glyph->height, glyph->stride,
                        kFontPixels + glyph->offset, black);
        }
        pen_x += glyph->advance;
    }
    return pen_x - x;
}

void Canvas::draw_text_scrolled(int x, int y, int max_width, const char *text, int size,
                                int x_offset, FontKind kind, bool black) {
    const BitmapFont *font = find_font(size, kind == FontKind::kNumeric);
    if (!font || !text || max_width <= 0) return;
    int pen_x = x + x_offset;
    const char *cursor = text;
    while (*cursor) {
        const uint32_t cp = next_utf8(cursor);
        const Glyph *glyph = find_glyph(font, cp);
        if (!glyph) glyph = find_glyph(font, '?');
        if (!glyph) continue;
        if (pen_x >= x + max_width) break;
        if (pen_x + glyph->advance > x) {
            for (int yy = 0; yy < glyph->height; ++yy) {
                for (int xx = 0; xx < glyph->width; ++xx) {
                    const int px = pen_x + glyph->x_offset + xx;
                    if (px < x || px >= x + max_width) continue;
                    if (kFontPixels[glyph->offset + yy * glyph->stride + xx / 8] &
                        (0x80 >> (xx % 8)))
                        set_pixel(px, y + glyph->y_offset + yy, black);
                }
            }
        }
        pen_x += glyph->advance;
    }
}

std::size_t Canvas::black_count() const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < pixels_.size(); ++i) {
        uint8_t value = pixels_[i];
        while (value) { value &= value - 1; ++count; }
    }
    return count;
}

bool Canvas::save_pbm(const char *path) const {
    std::FILE *file = std::fopen(path, "wb");
    if (!file) return false;
    std::fprintf(file, "P4\n%d %d\n", kWidth, kHeight);
    const bool ok = std::fwrite(pixels_.data(), 1, pixels_.size(), file) == pixels_.size();
    return std::fclose(file) == 0 && ok;
}

}  // namespace panel


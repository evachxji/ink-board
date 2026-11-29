#include <cassert>
#include <cstdio>
#include "display_region.h"
#include "dashboard.h"

int main() {
    DisplayWindow w = {};
    assert(make_landscape_window({0, 0, 399, 299}, w));
    assert(w.rect.x0 == 0 && w.rect.y0 == 0 && w.rect.x1 == 399 && w.rect.y1 == 299);
    assert(w.column_start == 0x12 && w.column_end == 0x2A);
    assert(w.row_start == 0 && w.row_end == 0xC7);
    assert(w.block_start == 0 && w.block_count == 75);
    assert(window_byte_count(w) == 15000);

    assert(make_landscape_window({0, 0, 0, 0}, w));
    assert(w.rect.x0 == 0 && w.rect.x1 == 1 && w.rect.y0 == 0 && w.rect.y1 == 11);
    assert(w.column_start == 0x12 && w.column_end == 0x12);
    assert(w.row_start == 0 && w.row_end == 0);
    assert(w.block_start == 72 && w.block_count == 3);
    assert(window_byte_count(w) == 3);

    assert(make_landscape_window({399, 299, 399, 299}, w));
    assert(w.rect.x0 == 398 && w.rect.x1 == 399 && w.rect.y0 == 288 && w.rect.y1 == 299);
    assert(w.column_start == 0x2A && w.column_end == 0x2A);
    assert(w.row_start == 199 && w.row_end == 199);
    assert(w.block_start == 0 && w.block_count == 3);
    assert(window_byte_count(w) == 3);

    // The chat popup and its partial-refresh region share these bounds.
    assert(make_landscape_window({panel::kChatBubbleX0, panel::kChatBubbleY0,
                                  panel::kChatBubbleX1, panel::kChatBubbleY1}, w));
    assert(w.rect.x0 == 20 && w.rect.x1 == 379);
    assert(w.rect.y0 == 168 && w.rect.y1 == 299);
    assert(w.column_start == 0x20 && w.column_end == 0x2A);
    assert(w.row_start == 10 && w.row_end == 189);

    assert(make_landscape_window({8, 42, 130, 124}, w));
    assert(w.rect.x0 == 8 && w.rect.x1 == 131 && w.rect.y0 == 36 && w.rect.y1 == 131);
    assert(w.column_start == 0x15 && w.column_end == 0x1C);
    assert(w.row_start == 4 && w.row_end == 65);
    assert(w.block_start == 42 && w.block_count == 24);
    assert(window_byte_count(w) == 62 * 24);
    for (int row = w.row_start; row <= w.row_end; ++row)
        assert(row * 75 + w.block_start + w.block_count <= 15000);

    assert(!make_landscape_window({-1, 0, 10, 10}, w));
    assert(!make_landscape_window({0, -1, 10, 10}, w));
    assert(!make_landscape_window({0, 0, 400, 10}, w));
    assert(!make_landscape_window({0, 0, 10, 300}, w));
    assert(!make_landscape_window({20, 20, 10, 10}, w));
    assert(!make_landscape_window({20, 20, 30, 10}, w));

    std::puts("display_region tests passed");
    return 0;
}

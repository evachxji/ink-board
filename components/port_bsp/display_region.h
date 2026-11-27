#pragma once

// ST7305 native RAM is arranged as 12 source pixels by 2 gate lines per
// address. With the panel's landscape MADCTL=0x48 mapping, this becomes a
// 2-horizontal by 12-vertical pixel update window in the 400x300 canvas.
struct DisplayRect {
    int x0;
    int y0;
    int x1;
    int y1;
};

struct DisplayWindow {
    DisplayRect rect;
    int column_start;
    int column_end;
    int row_start;
    int row_end;
    int block_start;
    int block_count;
};

inline bool make_landscape_window(const DisplayRect &input, DisplayWindow &window) {
    if (input.x0 < 0 || input.y0 < 0 || input.x1 >= 400 || input.y1 >= 300 ||
        input.x0 > input.x1 || input.y0 > input.y1)
        return false;

    window.rect.x0 = input.x0 & ~1;
    window.rect.x1 = input.x1 | 1;
    window.rect.y0 = input.y0 - input.y0 % 12;
    window.rect.y1 = ((input.y1 + 1 + 11) / 12) * 12 - 1;

    // Landscape framebuffer bytes contain 2x4 pixels. Three consecutive
    // vertical blocks form one 12-line ST7305 column address.
    window.block_start = (300 - window.rect.y1 - 1) / 4;
    const int block_end = (300 - window.rect.y0 - 1) / 4;
    window.block_count = block_end - window.block_start + 1;
    // CASET addresses increase from the visible top to bottom. Only the
    // framebuffer block lookup is reversed; using block_start for CASET would
    // write a top-region update at the bottom of the panel.
    window.column_start = 0x12 + window.rect.y0 / 12;
    window.column_end = 0x12 + window.rect.y1 / 12;
    window.row_start = window.rect.x0 / 2;
    window.row_end = window.rect.x1 / 2;
    return true;
}

inline int window_byte_count(const DisplayWindow &window) {
    return (window.row_end - window.row_start + 1) * window.block_count;
}

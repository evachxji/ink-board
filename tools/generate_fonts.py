#!/usr/bin/env python3
"""Generate the fixed 1-bit fonts and weather asset used by the firmware."""
from pathlib import Path
import argparse
import string
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
CN_SIZES = (9, 10, 12, 13, 14, 15, 16, 18, 20, 27)
NUM_SIZES = (10, 13, 15, 18, 19, 20, 24, 27, 30, 31)
CN_EXTRA = (
    "星期账号年月日一二三四五六天涨平跌晴雨表实时金价元克上证券股沪深创业板"
    "↑↓¥°·喆"
)


def pack_image(image):
    image = image.point(lambda p: 255 if p >= 160 else 0, mode="1")
    stride = (image.width + 7) // 8
    output = []
    pixels = image.load()
    for y in range(image.height):
        for byte_x in range(stride):
            value = 0
            for bit in range(8):
                x = byte_x * 8 + bit
                if x < image.width and pixels[x, y] == 0:
                    value |= 0x80 >> bit
            output.append(value)
    return output


def weather_asset():
    im = Image.new("L", (400, 300), 255)
    d = ImageDraw.Draw(im)
    black = 0
    d.ellipse((12, 45, 30, 63), outline=black, width=2)
    for segment in [((21, 40), (21, 43)), ((5, 54), (9, 54)),
                    ((9, 42), (12, 45)), ((30, 42), (33, 45))]:
        d.line(segment, fill=black, width=2)
    d.line([(9, 76), (38, 76)], fill=black, width=3)
    d.arc((5, 61, 24, 81), 95, 270, fill=black, width=2)
    d.arc((17, 55, 42, 82), 180, 355, fill=black, width=2)
    d.arc((32, 63, 49, 81), 210, 90, fill=black, width=2)
    return im.crop((0, 40, 52, 84))


def weather_assets():
    # Preserve the existing sunny drawing, then use the matching 52x44 icon set.
    icons = [weather_asset()]
    folder = ROOT / "design" / "weather-icons"
    icons.extend(Image.open(folder / name).convert("L") for name in [
        "02-cloudy.png", "03-overcast.png", "04-light-rain.png",
        "05-moderate-rain.png", "06-heavy-rain.png", "07-thunderstorm.png",
        "08-sleet.png", "09-light-snow.png", "10-heavy-snow.png",
        "11-fog.png", "12-haze.png",
    ])
    return icons


def status_assets():
    capsule = Image.new("L", (125, 28), 255)
    cd = ImageDraw.Draw(capsule)
    # 与原胶囊完全一致的单像素轮廓，左扩部分不得额外加粗。
    cd.rounded_rectangle((0, 0, 124, 27), radius=14, outline=0, width=1)
    return capsule


def wifi_slash_asset():
    # 与参考 WiFi 关闭图标相同的斜杠：中间 3px，首尾 2px，范围 (1,1)-(22,22)。
    mask = Image.new("1", (24, 24), 0)
    for y in range(1, 23):
        for x in (y - 1, y, y + 1):
            if 1 <= x <= 22:
                mask.putpixel((x, y), 1)
    return mask


def ai_asset(off=False):
    image = Image.new("L", (24, 24), 255)
    draw = ImageDraw.Draw(image)
    font = ImageFont.truetype(r"C:\Windows\Fonts\consolab.ttf", 16)
    bbox = draw.textbbox((0, 0), "AI", font=font)
    x = (24 - (bbox[2] - bbox[0])) // 2 - bbox[0]
    y = (24 - (bbox[3] - bbox[1])) // 2 - bbox[1]
    draw.text((x, y), "AI", font=font, fill=0)
    if off:
        image.paste(0, (0, 0), wifi_slash_asset())
    return image


# 1-bit conversions of the reference project's 24x24 RGB565 assets:
# main/boards/waveshare-s3-rlcd-4.2/assets/icons/ui_img_*.c
STATUS_ICONS = {
    "wifi": [
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xff, 0x80, 0x07, 0xff, 0xe0, 0x1f, 0x81, 0xf8, 0x3c, 0x00, 0x7c,
        0x70, 0x00, 0x1e, 0x60, 0x7f, 0x06, 0x03, 0xff, 0xc0, 0x07, 0x83, 0xe0,
        0x0e, 0x00, 0xf0, 0x0c, 0x00, 0x30, 0x00, 0x3e, 0x00, 0x00, 0xff, 0x00,
        0x00, 0xc7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x00,
        0x00, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    ],
    "wifi_low": [
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3e, 0x00, 0x00, 0xff, 0x00,
        0x00, 0xc7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x00,
        0x00, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    ],
    "wifi_off": [
        0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x70, 0x00, 0x00, 0x38, 0x00, 0x00,
        0x1c, 0x3f, 0x00, 0x0e, 0x3f, 0xe0, 0x0f, 0x01, 0xf8, 0x3f, 0x80, 0x3c,
        0x79, 0xc0, 0x1e, 0x60, 0xe0, 0x06, 0x03, 0xf0, 0x40, 0x07, 0xb8, 0xe0,
        0x0e, 0x1c, 0x70, 0x0c, 0x0e, 0x30, 0x00, 0x3f, 0x00, 0x00, 0xff, 0x80,
        0x00, 0xc7, 0xc0, 0x00, 0x00, 0xe0, 0x00, 0x00, 0x70, 0x00, 0x18, 0x38,
        0x00, 0x18, 0x1c, 0x00, 0x00, 0x0e, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00,
    ],
    "battery_full": [
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x3f, 0xff, 0xc0, 0x7f, 0xff, 0xe0, 0x60, 0x00, 0x60,
        0x60, 0x00, 0x60, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
        0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x60, 0x00, 0x60,
        0x60, 0x00, 0x60, 0x7f, 0xff, 0xe0, 0x3f, 0xff, 0xc0, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    ],
    "battery_medium": [
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x3f, 0xff, 0xc0, 0x7f, 0xff, 0xe0, 0x60, 0x00, 0x60,
        0x60, 0x00, 0x60, 0x66, 0x60, 0x66, 0x66, 0x60, 0x66, 0x66, 0x60, 0x66,
        0x66, 0x60, 0x66, 0x66, 0x60, 0x66, 0x66, 0x60, 0x66, 0x60, 0x00, 0x60,
        0x60, 0x00, 0x60, 0x7f, 0xff, 0xe0, 0x3f, 0xff, 0xc0, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    ],
    "battery_low": [
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x3f, 0xff, 0xc0, 0x7f, 0xff, 0xe0, 0x60, 0x00, 0x60,
        0x60, 0x00, 0x60, 0x66, 0x00, 0x66, 0x66, 0x00, 0x66, 0x66, 0x00, 0x66,
        0x66, 0x00, 0x66, 0x66, 0x00, 0x66, 0x66, 0x00, 0x66, 0x60, 0x00, 0x60,
        0x60, 0x00, 0x60, 0x7f, 0xff, 0xe0, 0x3f, 0xff, 0xc0, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    ],
}

# Digits and punctuation from alibaba_puhui_16.c in the same reference board.
STATUS_NUM_16 = [
    ("-", 7, 1, 8, 5, 1, [0xf8]),
    ("0", 9, 1, 3, 7, 11, [0x38, 0x44, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x44, 0x38]),
    ("1", 9, 2, 3, 4, 11, [0x70, 0xd0, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10]),
    ("2", 9, 0, 3, 7, 11, [0x7c, 0x06, 0x02, 0x02, 0x02, 0x04, 0x0c, 0x18, 0x30, 0x60, 0xfe]),
    ("3", 9, 1, 3, 7, 11, [0x7c, 0x02, 0x02, 0x06, 0x38, 0x06, 0x02, 0x02, 0x02, 0x04, 0xf8]),
    ("4", 9, 1, 3, 8, 11, [0x0c, 0x0c, 0x14, 0x34, 0x24, 0x44, 0xc4, 0xff, 0x04, 0x04, 0x04]),
    ("5", 9, 1, 3, 7, 11, [0x7c, 0x40, 0x40, 0x40, 0x7c, 0x06, 0x02, 0x02, 0x02, 0x04, 0xf8]),
    ("6", 9, 1, 3, 7, 11, [0x1c, 0x30, 0x40, 0x80, 0xbc, 0xc6, 0x82, 0x82, 0x82, 0x46, 0x7c]),
    ("7", 9, 1, 3, 7, 11, [0xfe, 0x02, 0x04, 0x04, 0x0c, 0x08, 0x18, 0x10, 0x30, 0x20, 0x60]),
    ("8", 9, 1, 3, 7, 11, [0x3c, 0x42, 0x42, 0x42, 0x3c, 0x46, 0x82, 0x82, 0x82, 0xc6, 0x7c]),
    ("9", 9, 1, 3, 7, 11, [0x38, 0x44, 0x82, 0x82, 0x82, 0xc6, 0x7a, 0x02, 0x04, 0x18, 0x70]),
    ("%", 13, 1, 3, 11, 11, [0x71, 0x80, 0x89, 0x00, 0x8b, 0x00, 0x8a, 0x00, 0x8e, 0x00, 0x75, 0xc0, 0x0e, 0x20, 0x0a, 0x20, 0x1a, 0x20, 0x12, 0x20, 0x31, 0xc0]),
]


def format_bytes(values, indent="    "):
    lines = []
    for i in range(0, len(values), 16):
        lines.append(indent + ", ".join(f"0x{v:02x}" for v in values[i:i+16]) + ",")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cn-font", default=r"C:\Windows\Fonts\simhei.ttf")
    parser.add_argument("--num-font", default=r"C:\Windows\Fonts\consolab.ttf")
    args = parser.parse_args()
    bitmap = []
    glyph_tables = []
    font_entries = []
    ascii_chars = [chr(i) for i in range(32, 127)]
    gb2312_chars = []
    for high in range(0xa1, 0xf8):
        for low in range(0xa1, 0xff):
            try:
                gb2312_chars.append(bytes((high, low)).decode("gb2312"))
            except UnicodeDecodeError:
                pass

    gbk_chars = []
    for high in range(0x81, 0x100):
        for low in list(range(0x40, 0x7f)) + list(range(0x80, 0xff)):
            try:
                gbk_chars.append(bytes((high, low)).decode("gbk"))
            except UnicodeDecodeError:
                pass

    for numeric, sizes, path in ((False, CN_SIZES, args.cn_font),
                                 (True, NUM_SIZES, args.num_font)):
        base_chars = ascii_chars + (list(CN_EXTRA) if not numeric else list("↑↓¥°"))
        for size in sizes:
            chars = base_chars
            if not numeric and size == 16:
                chars = chars + gbk_chars + gb2312_chars
            elif not numeric and size > 16:
                chars = chars + gb2312_chars
            chars = sorted(set(chars), key=ord)
            font = ImageFont.truetype(path, size)
            table_name = f"kGlyphs_{'num' if numeric else 'cn'}_{size}"
            rows = []
            for ch in chars:
                bbox = font.getbbox(ch, anchor="la")
                advance = int(round(font.getlength(ch)))
                if bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
                    offset, packed, width, height, stride = 0, [], 0, 0, 0
                    x0 = y0 = 0
                else:
                    x0, y0, x1, y1 = bbox
                    width, height = x1 - x0, y1 - y0
                    glyph = Image.new("L", (width, height), 255)
                    gd = ImageDraw.Draw(glyph)
                    gd.text((-x0, -y0), ch, font=font, fill=0, anchor="la")
                    packed = pack_image(glyph)
                    stride = (width + 7) // 8
                    offset = len(bitmap)
                    bitmap.extend(packed)
                rows.append(
                    f"    {{{ord(ch)}u, {offset}u, {advance}, {x0}, {y0}, {width}, {height}, {stride}}},"
                )
            glyph_tables.append(f"static const Glyph {table_name}[] = {{\n" + "\n".join(rows) + "\n};\n")
            font_entries.append(
                f"    {{{size}, {str(numeric).lower()}, {len(chars)}, {table_name}}},"
            )

    status_rows = []
    for ch, advance, x0, y0, width, height, packed in sorted(STATUS_NUM_16, key=lambda row: ord(row[0])):
        offset = len(bitmap)
        bitmap.extend(packed)
        status_rows.append(
            f"    {{{ord(ch)}u, {offset}u, {advance}, {x0}, {y0}, {width}, {height}, {(width + 7) // 8}}},"
        )
    glyph_tables.append("static const Glyph kGlyphs_num_16[] = {\n" + "\n".join(status_rows) + "\n};\n")
    font_entries.append(f"    {{16, true, {len(STATUS_NUM_16)}, kGlyphs_num_16}},")

    weather = weather_asset()
    weather_packed = ",\n".join(
        "    {" + format_bytes(pack_image(image)) + "    }" for image in weather_assets())
    capsule = status_assets()
    capsule_packed = pack_image(capsule)
    header = f'''#pragma once
// Generated by tools/generate_fonts.py. Do not edit by hand.
#include <cstddef>
#include <cstdint>

namespace panel {{

struct Glyph {{
    uint32_t codepoint;
    uint32_t offset;
    int16_t advance;
    int8_t x_offset, y_offset;
    uint8_t width, height, stride;
}};

struct BitmapFont {{
    uint8_t size;
    bool numeric;
    uint16_t glyph_count;
    const Glyph *glyphs;
}};

static const uint8_t kFontPixels[] = {{
{format_bytes(bitmap)}
}};

{chr(10).join(glyph_tables)}
static const BitmapFont kFonts[] = {{
{chr(10).join(font_entries)}
}};

inline const BitmapFont *find_font(int size, bool numeric) {{
    for (std::size_t i = 0; i < sizeof(kFonts) / sizeof(kFonts[0]); ++i) {{
        if (kFonts[i].size == size && kFonts[i].numeric == numeric) return &kFonts[i];
    }}
    return nullptr;
}}

inline const Glyph *find_glyph(const BitmapFont *font, uint32_t codepoint) {{
    if (!font) return nullptr;
    uint16_t left = 0, right = font->glyph_count;
    while (left < right) {{
        const uint16_t middle = left + (right - left) / 2;
        if (font->glyphs[middle].codepoint < codepoint) left = middle + 1;
        else right = middle;
    }}
    return left < font->glyph_count && font->glyphs[left].codepoint == codepoint
               ? &font->glyphs[left] : nullptr;
}}

static const int kWeatherWidth = {weather.width};
static const int kWeatherHeight = {weather.height};
static const int kWeatherStride = {(weather.width + 7) // 8};
static const uint8_t kWeatherPixels[][kWeatherStride * kWeatherHeight] = {{
{weather_packed}
}};

static const int kStatusCapsuleWidth = 125;
static const int kStatusCapsuleHeight = 28;
static const int kStatusCapsuleStride = 16;
static const uint8_t kStatusCapsulePixels[] = {{
{format_bytes(capsule_packed)}
}};

static const int kAiWidth = 24;
static const int kAiHeight = 24;
static const int kAiStride = 3;
static const uint8_t kAiPixels[] = {{
{format_bytes(pack_image(ai_asset()))}
}};
static const uint8_t kAiOffPixels[] = {{
{format_bytes(pack_image(ai_asset(True)))}
}};

static const int kWifiWidth = 24;
static const int kWifiHeight = 24;
static const int kWifiStride = 3;
static const uint8_t kWifiPixels[] = {{
{format_bytes(STATUS_ICONS["wifi"])}
}};
static const uint8_t kWifiLowPixels[] = {{
{format_bytes(STATUS_ICONS["wifi_low"])}
}};
static const uint8_t kWifiOffPixels[] = {{
{format_bytes(STATUS_ICONS["wifi_off"])}
}};
static const uint8_t kBatteryFullPixels[] = {{
{format_bytes(STATUS_ICONS["battery_full"])}
}};
static const uint8_t kBatteryMediumPixels[] = {{
{format_bytes(STATUS_ICONS["battery_medium"])}
}};
static const uint8_t kBatteryLowPixels[] = {{
{format_bytes(STATUS_ICONS["battery_low"])}
}};

}}  // namespace panel
'''
    output = ROOT / "main" / "fonts.h"
    output.write_text(header, encoding="utf-8")
    print(f"wrote {output}: {len(bitmap)} font bytes, {len(glyph_tables)} fonts")


if __name__ == "__main__":
    main()


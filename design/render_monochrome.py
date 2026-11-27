from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parent
W, H = 400, 300
BLACK, WHITE = 0, 255
im = Image.new("L", (W, H), WHITE)
d = ImageDraw.Draw(im)
CN = r"C:\Windows\Fonts\simhei.ttf"
NUM = r"C:\Windows\Fonts\consolab.ttf"


def font(size, numeric=False):
    return ImageFont.truetype(NUM if numeric else CN, size)


def text(x, y, value, size, *, numeric=False, anchor="la", fill=BLACK):
    d.text((x, y), value, font=font(size, numeric), fill=fill, anchor=anchor, spacing=0)


def line(points, width=1):
    d.line(points, fill=BLACK, width=width)


# Status bar: matching bold time/date, numeric battery, rightmost Wi-Fi.
text(8, 3, "14", 27)
colon_x = 8 + font(27).getlength("14")
text(colon_x, 0, ":", 27)
minute_x = colon_x + font(27).getlength(":")
text(minute_x, 3, "26", 27)
text(100, 7, "11月27日 星期五", 20)
d.rounded_rectangle((294, 5, 391, 28), radius=10, outline=BLACK, width=1)
d.arc((303, 12, 321, 28), 210, 330, fill=BLACK, width=2)
d.arc((306, 16, 318, 28), 210, 330, fill=BLACK, width=2)
d.arc((309, 20, 315, 26), 210, 330, fill=BLACK, width=2)
d.line((303, 9, 319, 25), fill=BLACK, width=2)
d.rectangle((329, 12, 345, 20), outline=BLACK, width=1)
d.rectangle((346, 15, 347, 17), fill=BLACK)
for x in (331, 336, 341):
    d.rectangle((x, 14, x+2, 18), fill=BLACK)
text(383, 9, "93%", 16, numeric=True, anchor="ra")
text(384, 9, "93%", 16, numeric=True, anchor="ra")
line([(8, 34), (392, 34)], 2)
line([(254, 42), (254, 293)], 1)

# Upper-left: temperature/slash/humidity and gold in one row.
d.ellipse((12, 45, 30, 63), outline=BLACK, width=2)
for segment in [((21, 40), (21, 43)), ((5, 54), (9, 54)), ((9, 42), (12, 45)), ((30, 42), (33, 45))]:
    line(list(segment), 2)
line([(9, 76), (38, 76)], 3)
d.arc((5, 61, 24, 81), 95, 270, fill=BLACK, width=2)
d.arc((17, 55, 42, 82), 180, 355, fill=BLACK, width=2)
d.arc((32, 63, 49, 81), 210, 90, fill=BLACK, width=2)
text(54, 48, "23°", 20, numeric=True)
line([(80, 84), (105, 48)], 3)
text(94, 68, "56%", 20, numeric=True)
text(142, 44, "实时金价", 20)
text(142, 68, "946.80", 24, numeric=True)

# Upper-right: two Kimi accounts, each with interval and weekly quotas.
text(264, 43, "KIMI 01", 15, numeric=True)
text(264, 69, "Slide", 15)
text(265, 69, "Slide", 15)
text(392, 68, "2h14m/68%", 15, numeric=True, anchor="ra")
d.rectangle((264, 86, 392, 98), outline=BLACK, width=1)
d.rectangle((266, 88, 349, 96), fill=BLACK)
text(264, 119, "Week", 15)
text(392, 118, "3d1h/85%", 15, numeric=True, anchor="ra")
d.rectangle((264, 136, 392, 148), outline=BLACK, width=1)
d.rectangle((266, 138, 372, 146), fill=BLACK)
line([(264, 165), (392, 165)], 1)

text(264, 174, "KIMI 02", 15, numeric=True)
text(264, 200, "Slide", 15)
text(265, 200, "Slide", 15)
text(392, 199, "48m/42%", 15, numeric=True, anchor="ra")
d.rectangle((264, 217, 392, 229), outline=BLACK, width=1)
d.rectangle((266, 219, 318, 227), fill=BLACK)
text(264, 250, "Week", 15)
text(392, 249, "5d1h/63%", 15, numeric=True, anchor="ra")
d.rectangle((264, 267, 392, 279), outline=BLACK, width=1)
d.rectangle((266, 269, 344, 277), fill=BLACK)

# Bottom-left: three large indices and reference-style breadth bar.
line([(8, 118), (246, 118)], 2)
for x, name, value, change in [
    (8, "上证", "3876.42", "+0.42%"),
    (88, "沪深300", "4612.38", "+0.68%"),
    (168, "创业板", "3056.18", "-0.21%"),
]:
    text(x, 130, name, 18)
    text(x, 160, value, 18, numeric=True)
    text(x, 190, change, 15, numeric=True)
line([(84, 126), (84, 204)], 1)
line([(164, 126), (164, 204)], 1)
line([(8, 211), (246, 211)], 1)
text(8, 227, "跌1786", 18)
text(246, 227, "涨3482", 18, anchor="ra")

# Declining hatch on the left, advancing solid on the right.
bar_x0, bar_y0, bar_x1, bar_y1 = 8, 262, 246, 276
down_end = 88
hatch_end = min(down_end+4, bar_x1-1)
for start_x in range(bar_x0-14, hatch_end, 7):
    x1 = max(start_x, bar_x0+1)
    x2 = min(start_x+14, hatch_end)
    y1 = bar_y1-2-(x1-start_x)
    y2 = bar_y1-2-(x2-start_x)
    if y1 <= bar_y0+1:
        x1 += bar_y0+2-y1
        y1 = bar_y0+2
    if y2 <= bar_y0+1:
        x2 -= bar_y0+2-y2
        y2 = bar_y0+2
    if x1 <= x2:
        d.line((x1, y1, x2, y2), fill=BLACK, width=1)
for y in range(bar_y0+1, bar_y1):
    edge = max(down_end+4-(y-bar_y0-1)*6//(bar_y1-bar_y0-2), bar_x0+1)
    d.line((edge, y, bar_x1-1, y), fill=BLACK, width=1)
d.rectangle((bar_x0, bar_y0, bar_x1, bar_y1), outline=BLACK, width=1)

# Force a genuine 1-bit image. Nearest-neighbor preview exposes real pixels.
mono = im.point(lambda p: WHITE if p >= 160 else BLACK, mode="1")
mono.save(OUT / "dashboard-1bit.png")
mono.resize((1200, 900), Image.Resampling.NEAREST).save(OUT / "dashboard-1bit-preview.png")
print("wrote", OUT / "dashboard-1bit.png")
print("wrote", OUT / "dashboard-1bit-preview.png")


from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "design" / "weather-icons"
OUT.mkdir(parents=True, exist_ok=True)
W, H = 52, 44
BLACK, WHITE = 0, 255


def canvas():
    im = Image.new("L", (W, H), WHITE)
    return im, ImageDraw.Draw(im)


def sun(d, cx=26, cy=17, r=8, rays=True):
    d.ellipse((cx-r, cy-r, cx+r, cy+r), outline=BLACK, width=2)
    if rays:
        for segment in [
            ((cx, cy-r-5), (cx, cy-r-2)),
            ((cx, cy+r+2), (cx, cy+r+5)),
            ((cx-r-5, cy), (cx-r-2, cy)),
            ((cx+r+2, cy), (cx+r+5, cy)),
            ((cx-r-4, cy-r-4), (cx-r-2, cy-r-2)),
            ((cx+r+2, cy-r-2), (cx+r+4, cy-r-4)),
            ((cx-r-4, cy+r+4), (cx-r-2, cy+r+2)),
            ((cx+r+2, cy+r+2), (cx+r+4, cy+r+4)),
        ]:
            d.line(segment, fill=BLACK, width=2)


def cloud(d, x=3, y=5, large=False):
    if large:
        d.arc((x, y+8, x+18, y+28), 80, 275, fill=BLACK, width=2)
        d.arc((x+8, y, x+36, y+29), 175, 355, fill=BLACK, width=2)
        d.arc((x+27, y+9, x+46, y+28), 205, 100, fill=BLACK, width=2)
        d.line((x+4, y+23, x+42, y+23), fill=BLACK, width=3)
    else:
        d.arc((x, y+7, x+16, y+25), 85, 275, fill=BLACK, width=2)
        d.arc((x+7, y, x+33, y+26), 175, 355, fill=BLACK, width=2)
        d.arc((x+25, y+8, x+43, y+25), 205, 100, fill=BLACK, width=2)
        d.line((x+4, y+21, x+39, y+21), fill=BLACK, width=3)


def drop(d, x, y):
    d.line((x+2, y, x, y+5), fill=BLACK, width=2)
    d.line((x, y+5, x+2, y+9), fill=BLACK, width=2)


def snowflake(d, cx, cy, r=4):
    d.line((cx-r, cy, cx+r, cy), fill=BLACK, width=1)
    d.line((cx, cy-r, cx, cy+r), fill=BLACK, width=1)
    d.line((cx-r+1, cy-r+1, cx+r-1, cy+r-1), fill=BLACK, width=1)
    d.line((cx-r+1, cy+r-1, cx+r-1, cy-r+1), fill=BLACK, width=1)


def lightning(d, x=23, y=27):
    d.polygon([(x+4, y), (x, y+7), (x+4, y+7), (x+1, y+15),
               (x+10, y+5), (x+6, y+5), (x+9, y)], outline=BLACK)
    d.line((x+4, y, x, y+7, x+4, y+7, x+1, y+15), fill=BLACK, width=2)


def base_with_sun():
    im, d = canvas()
    sun(d, 20, 13, 7)
    cloud(d, 3, 10)
    return im, d


def base_cloud(large=False):
    im, d = canvas()
    cloud(d, 3, 5, large)
    return im, d


def icon_sunny():
    im, d = canvas()
    sun(d, 26, 22, 10)
    return im


def icon_cloudy():
    return base_with_sun()[0]


def icon_overcast():
    im, d = canvas()
    cloud(d, 0, 7)
    cloud(d, 8, 14, True)
    return im


def rain(count):
    im, d = base_cloud()
    positions = {1: [26], 2: [18, 34], 3: [12, 26, 40]}[count]
    for x in positions:
        drop(d, x, 31)
    return im


def icon_thunderstorm():
    im, d = base_cloud()
    lightning(d, 22, 27)
    drop(d, 39, 31)
    return im


def icon_sleet():
    im, d = base_cloud()
    drop(d, 16, 31)
    snowflake(d, 35, 35, 5)
    return im


def snow(count):
    im, d = base_cloud()
    positions = {1: [26], 2: [17, 35], 3: [10, 26, 42]}[count]
    for x in positions:
        snowflake(d, x, 35, 4)
    return im


def icon_fog():
    im, d = base_cloud()
    for y, x0, x1 in [(31, 8, 44), (36, 3, 39), (41, 10, 47)]:
        d.line((x0, y, x1, y), fill=BLACK, width=2)
    return im


def icon_haze():
    im, d = canvas()
    sun(d, 26, 16, 8, rays=False)
    for y, x0, x1 in [(29, 7, 44), (35, 2, 38), (41, 11, 48)]:
        d.line((x0, y, x1, y), fill=BLACK, width=2)
    for x, y in [(5, 10), (44, 8), (8, 23), (46, 23)]:
        d.rectangle((x, y, x+1, y+1), fill=BLACK)
    return im


ICONS = [
    ("01-sunny", "晴", icon_sunny),
    ("02-cloudy", "多云", icon_cloudy),
    ("03-overcast", "阴", icon_overcast),
    ("04-light-rain", "小雨", lambda: rain(1)),
    ("05-moderate-rain", "中雨", lambda: rain(2)),
    ("06-heavy-rain", "大雨", lambda: rain(3)),
    ("07-thunderstorm", "雷阵雨", icon_thunderstorm),
    ("08-sleet", "雨夹雪", icon_sleet),
    ("09-light-snow", "小雪", lambda: snow(1)),
    ("10-heavy-snow", "大雪", lambda: snow(3)),
    ("11-fog", "雾", icon_fog),
    ("12-haze", "霾", icon_haze),
]

images = []
for slug, label, factory in ICONS:
    image = factory().point(lambda p: WHITE if p >= 160 else BLACK, mode="1")
    image.save(OUT / f"{slug}.png")
    images.append((slug, label, image))

# Contact sheet uses nearest-neighbor enlargement to expose the actual pixels.
scale = 5
cell_w, cell_h = 300, 280
sheet = Image.new("L", (cell_w * 4, cell_h * 3), WHITE)
draw = ImageDraw.Draw(sheet)
font = ImageFont.truetype(r"C:\Windows\Fonts\simhei.ttf", 24)
for index, (slug, label, image) in enumerate(images):
    col, row = index % 4, index // 4
    ox, oy = col * cell_w, row * cell_h
    enlarged = image.resize((W * scale, H * scale), Image.Resampling.NEAREST).convert("L")
    sheet.paste(enlarged, (ox + (cell_w - W * scale) // 2, oy + 20))
    bbox = draw.textbbox((0, 0), label, font=font)
    draw.text((ox + (cell_w - (bbox[2] - bbox[0])) // 2, oy + 250), label,
              font=font, fill=BLACK)

sheet.save(ROOT / "design" / "weather-icons-preview.png")
print(f"wrote {len(images)} icons to {OUT}")
print(ROOT / "design" / "weather-icons-preview.png")

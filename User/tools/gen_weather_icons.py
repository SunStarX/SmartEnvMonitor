# Generate Meteocons-style weather icons for LVGL (RGB565 chroma key)
import math
import pathlib

from PIL import Image, ImageDraw

OUT_C = pathlib.Path(__file__).resolve().parent.parent / "ui" / "ui_weather_icons.c"
OUT_H = pathlib.Path(__file__).resolve().parent.parent / "ui" / "ui_weather_icons.h"
W = H = 64
SCALE = 4
CK = (255, 0, 255)


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)


def new_canvas():
    s = W * SCALE
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def paste_circle(im, cx, cy, r, color):
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=color)
    return Image.alpha_composite(im, layer)


def paste_round_rect(im, box, radius, color):
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.rounded_rectangle(box, radius=radius, fill=color)
    return Image.alpha_composite(im, layer)


def downscale(im):
    return im.resize((W, H), Image.Resampling.LANCZOS)


def to_buf(im):
    buf = []
    ck = rgb565(*CK)
    for y in range(H):
        for x in range(W):
            r, g, b, a = im.getpixel((x, y))
            if a < 40:
                buf.append(ck)
            else:
                buf.append(rgb565(r, g, b))
    return buf


def icon_sun():
    im, _ = new_canvas()
    s = W * SCALE
    cx = cy = s // 2
    y1 = (255, 210, 60, 255)
    y2 = (255, 170, 30, 255)
    im = paste_circle(im, cx, cy, 52, y2)
    im = paste_circle(im, cx, cy, 44, y1)
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for i in range(8):
        a = i * math.pi / 4
        x1 = cx + math.cos(a) * 68
        y1p = cy + math.sin(a) * 68
        x2 = cx + math.cos(a) * 96
        y2p = cy + math.sin(a) * 96
        d.line((x1, y1p, x2, y2p), fill=(255, 220, 80, 255), width=14)
    im = Image.alpha_composite(im, layer)
    return downscale(im)


def icon_cloud_base(im, tone):
    s = W * SCALE
    im = paste_circle(im, s * 0.34, s * 0.58, 46, tone)
    im = paste_circle(im, s * 0.52, s * 0.48, 54, tone)
    im = paste_circle(im, s * 0.72, s * 0.56, 44, tone)
    im = paste_round_rect(im, (s * 0.18, s * 0.50, s * 0.84, s * 0.72), 36, tone)
    return im


def icon_cloud():
    im, _ = new_canvas()
    tone = (245, 248, 255, 255)
    shadow = (210, 220, 235, 255)
    im = icon_cloud_base(im, shadow)
    im = paste_round_rect(im, (W * SCALE * 0.18, W * SCALE * 0.48, W * SCALE * 0.84, W * SCALE * 0.70), 36, tone)
    im = paste_circle(im, W * SCALE * 0.34, W * SCALE * 0.56, 46, tone)
    im = paste_circle(im, W * SCALE * 0.52, W * SCALE * 0.46, 54, tone)
    im = paste_circle(im, W * SCALE * 0.72, W * SCALE * 0.54, 44, tone)
    return downscale(im)


def icon_rain():
    im, _ = new_canvas()
    s = W * SCALE
    tone = (230, 236, 246, 255)
    im = icon_cloud_base(im, tone)
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for i, ox in enumerate((0.30, 0.48, 0.66)):
        x = s * ox
        d.line((x, s * 0.74, x - 10, s * 0.92), fill=(70, 160, 255, 255), width=10)
        d.ellipse((x - 14, s * 0.90, x + 2, s * 0.98), fill=(110, 190, 255, 255))
    im = Image.alpha_composite(im, layer)
    return downscale(im)


def icon_storm():
    im, _ = new_canvas()
    s = W * SCALE
    tone = (200, 210, 225, 255)
    im = icon_cloud_base(im, tone)
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    pts = [
        (s * 0.38, s * 0.72),
        (s * 0.46, s * 0.84),
        (s * 0.42, s * 0.84),
        (s * 0.54, s * 0.98),
        (s * 0.44, s * 0.82),
        (s * 0.50, s * 0.82),
        (s * 0.38, s * 0.72),
    ]
    d.polygon(pts, fill=(255, 220, 70, 255))
    im = Image.alpha_composite(im, layer)
    return downscale(im)


def icon_hot():
    im, _ = new_canvas()
    s = W * SCALE
    cx = cy = s // 2
    im = paste_circle(im, cx, cy, 52, (255, 120, 60, 255))
    im = paste_circle(im, cx, cy, 44, (255, 200, 70, 255))
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for i in range(8):
        a = i * math.pi / 4
        x1 = cx + math.cos(a) * 68
        y1p = cy + math.sin(a) * 68
        x2 = cx + math.cos(a) * 92
        y2p = cy + math.sin(a) * 92
        d.line((x1, y1p, x2, y2p), fill=(255, 150, 50, 255), width=12)
    im = Image.alpha_composite(im, layer)
    return downscale(im)


ICONS = [
    ("sun", icon_sun()),
    ("cloud", icon_cloud()),
    ("rain", icon_rain()),
    ("storm", icon_storm()),
    ("hot", icon_hot()),
]


def emit_buf(buf):
    lines = []
    for y in range(H):
        row = buf[y * W : (y + 1) * W]
        lines.append("    " + ", ".join(f"0x{v:04x}" for v in row) + ",")
    return "\n".join(lines)


parts_c = ['#include "lvgl.h"', '#include "./ui_weather_icons.h"', ""]
parts_h = [
    "#ifndef UI_WEATHER_ICONS_H",
    "#define UI_WEATHER_ICONS_H",
    "",
    '#include "lvgl.h"',
    "",
]

for name, im in ICONS:
    buf = to_buf(im)
    parts_c += [
        f"static const uint16_t ui_icon_{name}_map[] = {{",
        emit_buf(buf),
        "};",
        f"const lv_img_dsc_t ui_icon_{name} = {{",
        "    .header.always_zero = 0,",
        f"    .header.w = {W},",
        f"    .header.h = {H},",
        f"    .data_size = sizeof(ui_icon_{name}_map),",
        "    .header.cf = LV_IMG_CF_TRUE_COLOR_CHROMA_KEYED,",
        f"    .data = (const uint8_t *)ui_icon_{name}_map,",
        "};",
        "",
    ]
    parts_h.append(f"extern const lv_img_dsc_t ui_icon_{name};")

parts_h += ["", "#endif", ""]
OUT_C.write_text("\n".join(parts_c), encoding="utf-8")
OUT_H.write_text("\n".join(parts_h), encoding="utf-8")
print("Wrote", OUT_C)

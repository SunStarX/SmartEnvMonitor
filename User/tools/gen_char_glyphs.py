# 缺字小图 RGB565 色键，颜色直接烘焙进像素（不用 LVGL recolor）
import pathlib

from PIL import Image, ImageDraw, ImageFont

OUT_C = pathlib.Path(__file__).resolve().parent.parent / "ui" / "ui_char_glyphs.c"
OUT_H = pathlib.Path(__file__).resolve().parent.parent / "ui" / "ui_char_glyphs.h"
FONT_PATH = "C:/Windows/Fonts/msyh.ttc"
W = H = 18
CK = 0xF81F

GLYPHS = [
    ("shen", "\u6df1", (255, 255, 255)),
    ("zhen", "\u5733", (255, 255, 255)),
    ("shi_room", "\u5ba4", (184, 212, 240)),
    ("wai", "\u5916", (184, 212, 240)),
    ("nei", "\u5185", (184, 212, 240)),
    ("wen", "\u6e29", (255, 224, 130)),
    ("shi_wet", "\u6e7f", (129, 212, 250)),
    ("du", "\u5ea6", (184, 212, 240)),
    ("gao", "\u9ad8", (184, 212, 240)),
    ("di", "\u4f4e", (184, 212, 240)),
    ("ti", "\u4f53", (184, 212, 240)),
    ("gan", "\u611f", (184, 212, 240)),
    ("kong", "\u7a7a", (184, 212, 240)),
    ("qi", "\u6c14", (184, 212, 240)),
    ("feng", "\u98ce", (184, 212, 240)),
    ("su", "\u901f", (184, 212, 240)),
    ("ri", "\u65e5", (184, 212, 240)),
    ("chu", "\u51fa", (184, 212, 240)),
    ("luo", "\u843d", (184, 212, 240)),
    ("you", "\u4f18", (129, 199, 132)),
    ("liang", "\u826f", (255, 241, 118)),
]


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)


def render_char(ch, color):
    im = Image.new("RGBA", (W, H), (255, 0, 255, 255))
    try:
        font = ImageFont.truetype(FONT_PATH, 15, index=0)
    except TypeError:
        font = ImageFont.truetype(FONT_PATH, 15)
    draw = ImageDraw.Draw(im)
    bbox = draw.textbbox((0, 0), ch, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    x = (W - tw) // 2 - bbox[0]
    y = (H - th) // 2 - bbox[1]
    draw.text((x, y), ch, fill=(*color, 255), font=font)
    return im


def to_buf(im):
    ck = CK
    buf = []
    for y in range(H):
        for x in range(W):
            r, g, b, a = im.getpixel((x, y))
            if a < 48 or (r > 240 and g < 20 and b > 240):
                buf.append(ck)
            else:
                buf.append(rgb565(r, g, b))
    return buf


def emit(buf):
    lines = []
    for y in range(H):
        row = buf[y * W : (y + 1) * W]
        lines.append("    " + ", ".join(f"0x{v:04x}" for v in row) + ",")
    return "\n".join(lines)


parts_c = ['#include "lvgl.h"', '#include "./ui_char_glyphs.h"', ""]
parts_h = [
    "#ifndef UI_CHAR_GLYPHS_H",
    "#define UI_CHAR_GLYPHS_H",
    "#include \"lvgl.h\"",
    "",
]

for name, ch, _ in GLYPHS:
    buf = to_buf(render_char(ch, _))
    parts_c += [
        f"static const uint16_t ui_gly_{name}_map[] = {{",
        emit(buf),
        "};",
        f"const lv_img_dsc_t ui_gly_{name} = {{",
        "    .header.always_zero = 0,",
        f"    .header.w = {W},",
        f"    .header.h = {H},",
        f"    .data_size = sizeof(ui_gly_{name}_map),",
        "    .header.cf = LV_IMG_CF_TRUE_COLOR_CHROMA_KEYED,",
        f"    .data = (const uint8_t *)ui_gly_{name}_map,",
        "};",
        "",
    ]
    parts_h.append(f"extern const lv_img_dsc_t ui_gly_{name};")

parts_h += ["", "#endif", ""]
OUT_C.write_text("\n".join(parts_c), encoding="utf-8")
OUT_H.write_text("\n".join(parts_h), encoding="utf-8")
print("Wrote", OUT_C)

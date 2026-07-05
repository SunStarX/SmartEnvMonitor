# Generate ui_font_cn_extra.c via FreeType (msyh) — LVGL 8 bpp4, FORMAT0_TINY per glyph
import pathlib

import freetype

OUT = pathlib.Path(__file__).resolve().parent / "ui_font_cn_extra.c"
FONT_PATH = "C:/Windows/Fonts/msyh.ttc"
GLYPHS = [(0x5733, "圳"), (0x6E7F, "湿")]
PX = 16


def pack_bpp4(rows):
    out = []
    for row in rows:
        if len(row) % 2:
            row = row + [0]
        for i in range(0, len(row), 2):
            out.append((row[i] << 4) | row[i + 1])
    return out


def render_glyph(face, cp):
    face.set_pixel_sizes(PX, 0)
    face.load_char(chr(cp), freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_NORMAL)
    g = face.glyph
    bmp = g.bitmap
    w, h = bmp.width, bmp.rows
    pitch = bmp.pitch
    buf = bmp.buffer
    rows = []
    for y in range(h):
        line = []
        for x in range(w):
            v = buf[y * pitch + x]
            line.append(v >> 4)
        rows.append(line)
    asc = face.size.ascender >> 6
    return {
        "box_w": w,
        "box_h": h,
        "ofs_x": g.bitmap_left,
        "ofs_y": asc - g.bitmap_top,
        "adv_w": (g.advance.x >> 6) * 16,
        "data": pack_bpp4(rows),
    }


def emit_bytes(data, per_line=12):
    lines = []
    for i in range(0, len(data), per_line):
        chunk = data[i : i + per_line]
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    return "\n".join(lines)


face = freetype.Face(FONT_PATH)
rendered = []
for cp, name in GLYPHS:
    rendered.append((cp, name, render_glyph(face, cp)))

bitmap_parts = []
glyph_dsc = [
    "    { .bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0 }, /* id=0 */"
]
cmap_parts = []
idx = 0
gid = 1

for cp, name, g in rendered:
    bitmap_parts.append(f"    /* U+{cp:04X} \"{name}\" */")
    bitmap_parts.append(emit_bytes(g["data"]))
    glyph_dsc.append(
        f"    {{ .bitmap_index = {idx}, .adv_w = {g['adv_w']}, .box_w = {g['box_w']}, "
        f".box_h = {g['box_h']}, .ofs_x = {g['ofs_x']}, .ofs_y = {g['ofs_y']} }},"
    )
    cmap_parts.append(
        f"""    {{
        .range_start = {cp}, .range_length = 0, .glyph_id_start = {gid},
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0,
        .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }}"""
    )
    idx += len(g["data"])
    gid += 1

body = f'''/**
 * 补字库: 圳 湿 (FreeType msyh {PX}px, simsun 缺字)
 */
#include "lvgl.h"
#include "./font/ui_font_cn_extra.h"

LV_FONT_DECLARE(lv_font_simsun_16_cjk);

static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {{
{chr(10).join(bitmap_parts)}
}};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {{
{chr(10).join(glyph_dsc)}
}};

static const lv_font_fmt_txt_cmap_t cmaps[] = {{
{",".join(cmap_parts)}
}};

#if LV_VERSION_CHECK(8, 0, 0)
static lv_font_fmt_txt_glyph_cache_t cache;
#endif

static const lv_font_fmt_txt_dsc_t font_dsc = {{
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = {len(rendered)},
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LV_VERSION_CHECK(8, 0, 0)
    .cache = &cache
#endif
}};

const lv_font_t ui_font_cn_extra = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = 19,
    .base_line = 3,
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -2,
    .underline_thickness = 1,
#endif
    .fallback = &lv_font_simsun_16_cjk,
    .dsc = &font_dsc
}};
'''
OUT.write_text(body, encoding="utf-8")
print("Wrote", OUT, "sizes", [len(g["data"]) for _, _, g in rendered])

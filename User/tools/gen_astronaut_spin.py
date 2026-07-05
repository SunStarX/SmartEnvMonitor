# 从项目根目录 GIF 生成 LVGL 色键帧 -> ui_astronaut_data.inc
import pathlib

from PIL import Image, ImageSequence

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT_INC = pathlib.Path(__file__).resolve().parent.parent / "legacy" / "ui_astronaut" / "ui_astronaut_data.inc"

W = H = 48
MAX_FRAMES = 8
CK = (255, 0, 255)


def find_source_gif() -> pathlib.Path:
    explicit = ROOT / "航空航天漂浮在太空宇航员黑白gif图素材GIF图片制作素材下_爱给网_aigei_com.gif"
    if explicit.is_file():
        return explicit
    hits = [p for p in ROOT.glob("*.gif") if "Middlewares" not in str(p)]
    if not hits:
        raise SystemExit("未找到 GIF：请将宇航员 GIF 放在项目根目录")
    return hits[0]


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)


def frame_to_buf(im: Image.Image):
    im = im.convert("RGBA").resize((W, H), Image.Resampling.LANCZOS)
    ck = rgb565(*CK)
    buf = []
    for y in range(H):
        for x in range(W):
            r, g, b, a = im.getpixel((x, y))
            if a < 32:
                buf.append(ck)
            else:
                buf.append(rgb565(r, g, b))
    return buf


def emit_row(buf, y):
    row = buf[y * W : (y + 1) * W]
    return "    " + ", ".join(f"0x{v:04x}" for v in row) + ","


def load_frames(path: pathlib.Path):
    src = Image.open(path)
    total = getattr(src, "n_frames", 1)
    if total <= MAX_FRAMES:
        indices = list(range(total))
    else:
        step = total / MAX_FRAMES
        indices = [int(i * step) for i in range(MAX_FRAMES)]
    frames = []
    durations = []
    for idx in indices:
        src.seek(idx)
        fr = src.copy()
        durations.append(fr.info.get("duration", 40))
        frames.append(frame_to_buf(fr))
    period_ms = max(40, int(40 * (total / max(len(indices), 1))))
    return frames, period_ms


def main():
    gif = find_source_gif()
    frames, period_ms = load_frames(gif)
    n = len(frames)

    parts = [
        "/* 由 gen_astronaut_spin.py 从 GIF 生成，仅供 ui_desktop_tv.c #include */",
        f"/* 源: {gif.name} */",
        "#ifndef UI_ASTRO_DATA_INC",
        "#define UI_ASTRO_DATA_INC",
        "",
        f"#define UI_ASTRO_FRAME_COUNT {n}",
        f"#define UI_ASTRO_PERIOD {period_ms}",
        "",
    ]

    names = []
    for i, buf in enumerate(frames):
        name = f"ui_astro_spin_{i}"
        names.append(name)
        parts.append(f"static const uint16_t {name}_map[] = {{")
        for y in range(H):
            parts.append(emit_row(buf, y))
        parts += [
            "};",
            f"static const lv_img_dsc_t {name} = {{",
            "    .header.always_zero = 0,",
            f"    .header.w = {W},",
            f"    .header.h = {H},",
            f"    .data_size = sizeof({name}_map),",
            "    .header.cf = LV_IMG_CF_TRUE_COLOR_CHROMA_KEYED,",
            f"    .data = (const uint8_t *){name}_map,",
            "};",
            "",
        ]

    parts += [
        f"static const lv_img_dsc_t * const ui_astro_spin_frames[UI_ASTRO_FRAME_COUNT] = {{",
        "    " + ", ".join(f"&{n}" for n in names) + ",",
        "};",
        "",
        "#endif",
        "",
    ]

    OUT_INC.write_text("\n".join(parts), encoding="utf-8")
    rom_kb = n * W * H * 2 / 1024
    print(f"Wrote {OUT_INC} ({n} frames, {W}x{H}, ~{rom_kb:.1f}KB ROM, period {period_ms}ms)")
    print(f"Source: {gif}")


if __name__ == "__main__":
    main()

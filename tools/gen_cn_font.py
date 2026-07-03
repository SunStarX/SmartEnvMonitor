from PIL import Image, ImageFont, ImageDraw

chars = (
    "智能家居在线温度湿度客厅秒刷新传感器异常检查接线"
    "偏高注意通风过有害健康请及时除湿舒适环境正常低不易"
)

font = ImageFont.truetype(r"C:\Windows\Fonts\simsun.ttc", 15)


def glyph_bytes(ch):
    img = Image.new("1", (16, 16), 0)
    draw = ImageDraw.Draw(img)
    bbox = draw.textbbox((0, 0), ch, font=font)
    tw = bbox[2] - bbox[0]
    th = bbox[3] - bbox[1]
    x = (16 - tw) // 2 - bbox[0]
    y = (16 - th) // 2 - bbox[1]
    draw.text((x, y), ch, font=font, fill=1)
    out = []
    for row in range(16):
        for col_byte in range(2):
            b = 0
            for bit in range(8):
                px = col_byte * 8 + bit
                if px < 16 and img.getpixel((px, row)):
                    b |= (0x80 >> bit)
            out.append(b)
    return out


seen = set()
lines = []
for ch in chars:
    code = ch.encode("gbk")[0] * 256 + ch.encode("gbk")[1]
    if code in seen:
        continue
    seen.add(code)
    data = glyph_bytes(ch)
    hexs = ",".join("0x%02X" % b for b in data)
    lines.append("  {0x%04X, {%s}}, // %s" % (code, hexs, ch))

print("// count=%d" % len(lines))
print("\n".join(lines))

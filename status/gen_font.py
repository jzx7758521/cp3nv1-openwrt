#!/usr/bin/env python3
"""用 DejaVuSansMono 生成 8x16 位图字体（ASCII 32..126），输出 status/font8x16.h"""
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.exit("需要 pillow: pip install pillow")

FONT_CANDIDATES = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
    "C:/Windows/Fonts/consola.ttf",
]

path = None
for p in FONT_CANDIDATES:
    try:
        ImageFont.truetype(p, 16)
        path = p
        break
    except Exception:
        continue
if not path:
    sys.exit("找不到可用的等宽字体")

font = ImageFont.truetype(path, 14)
out = ["// 自动生成：gen_font.py（%s）" % path,
       "#ifndef FONT8X16_H", "#define FONT8X16_H",
       "static const unsigned char font8x16[95][16] = {"]

for code in range(32, 127):
    ch = chr(code)
    img = Image.new("1", (8, 16), 0)
    d = ImageDraw.Draw(img)
    d.text((0, 1), ch, font=font, fill=1)
    rows = []
    for y in range(16):
        b = 0
        for x in range(8):
            if img.getpixel((x, y)):
                b |= 0x80 >> x
        rows.append(b)
    out.append("  {" + ",".join("0x%02X" % b for b in rows) + "}, // %r" % ch)

out += ["};", "#endif"]
open("status/font8x16.h", "w").write("\n".join(out) + "\n")
print("font8x16.h 已生成")

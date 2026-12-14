#!/usr/bin/env python3
"""Draw the APPLE II shelf icon and write it into src/apps_local/ui/ToyboxIcons.h.

    python3 tools_local/toybox/apple2_icon.py [--preview out.png]

A generic home computer of the late 70s: a monitor with a prompt on it, on a
wedge-shaped keyboard. CrossRetro's own drawing in the shelf's 2px line style,
made as pixel art at each size rather than scaled, so the strokes stay crisp.
No Apple logo or other trademark. Packed the way gen_icons.py packs Lucide:
rows MSB-first, 1 = transparent, optical centre = mean y of the ink.
Needs Pillow.
"""
import argparse
import os
import re
import sys

from PIL import Image, ImageDraw

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HEADER = os.path.join(REPO, "src", "apps_local", "ui", "ToyboxIcons.h")
ALIAS = "apple2"


def draw(size):
    img = Image.new("1", (size, size), 1)
    d = ImageDraw.Draw(img)
    s = size / 32.0

    def r(v):
        return int(round(v * s))

    w = 2
    # Monitor.
    d.rounded_rectangle([r(6), r(3), r(25), r(18)], radius=r(2), outline=0, width=w)
    # The prompt: a chevron and a cursor bar.
    d.line([(r(10), r(7)), (r(13), r(10)), (r(10), r(13))], fill=0, width=w)
    d.line([(r(15), r(13)), (r(20), r(13))], fill=0, width=w)
    # Keyboard: a wedge, wider at the front.
    d.line([(r(5), r(21)), (r(26), r(21))], fill=0, width=w)
    d.line([(r(3), r(28)), (r(28), r(28))], fill=0, width=w)
    d.line([(r(5), r(21)), (r(3), r(28))], fill=0, width=w)
    d.line([(r(26), r(21)), (r(28), r(28))], fill=0, width=w)
    # A row of keys.
    for x in (8, 12, 16, 20):
        d.rectangle([r(x), r(24), r(x) + w - 1 + (1 if size >= 32 else 0), r(24) + 1], fill=0)
    return img


def pack(img):
    size = img.size[0]
    px = img.load()
    out = []
    ink_rows = []
    for y in range(size):
        for xb in range(0, size, 8):
            byte = 0
            for bit in range(8):
                x = xb + bit
                transparent = px[x, y] != 0
                byte = (byte << 1) | (1 if transparent else 0)
                if not transparent:
                    ink_rows.append(y)
            out.append(byte)
    centre = int(round(sum(ink_rows) / len(ink_rows))) if ink_rows else size // 2
    return out, centre


def emit(size, data, centre):
    name = f"icon_{ALIAS}_{size}"
    lines = []
    per = 18 if size == 24 else 19
    for i in range(0, len(data), per):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + per]))
    body = ",\n".join(lines)
    return (f"static const uint8_t {name}_bits[] = {{\n{body}}};\n"
            f"static const freeink::Icon {name} = {{{size}, {size}, {centre}, {name}_bits}};\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview")
    args = ap.parse_args()
    imgs = {s: draw(s) for s in (24, 32)}
    if args.preview:
        sheet = Image.new("L", (24 * 8 + 32 * 8 + 24, 32 * 8), 255)
        sheet.paste(imgs[24].convert("L").resize((24 * 8, 24 * 8), Image.NEAREST), (0, 0))
        sheet.paste(imgs[32].convert("L").resize((32 * 8, 32 * 8), Image.NEAREST), (24 * 8 + 24, 0))
        sheet.save(args.preview)
    raw = open(HEADER, "rb").read().decode("utf-8")
    eol = "\r\n" if "\r\n" in raw else "\n"
    text = raw.replace("\r\n", "\n")
    block = "".join(emit(s, *pack(imgs[s])) for s in (24, 32))
    pattern = re.compile(r"static const uint8_t icon_apple2_24_bits\[\].*?icon_apple2_32_bits\};\n", re.S)
    if pattern.search(text):
        text = pattern.sub(lambda _m: block, text)
    else:
        anchor = "static const uint8_t icon_gameboy_24_bits[]"
        if anchor not in text:
            sys.exit("anchor not found in ToyboxIcons.h")
        text = text.replace(anchor, block + anchor, 1)
    with open(HEADER, "w", encoding="utf-8", newline=eol) as f:
        f.write(text)
    print("wrote", ALIAS)


if __name__ == "__main__":
    main()

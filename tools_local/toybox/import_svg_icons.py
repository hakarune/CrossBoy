#!/usr/bin/env python3
"""Replace shelf icons in src/apps_local/ui/ToyboxIcons.h with the owner's SVGs.

    python3 tools_local/toybox/import_svg_icons.py [--preview out.png]

The SVGs live in `New Icons/` at the repo root, named however their author
named them; MAP below says which shelf icon each one replaces. Unlike Lucide's
line icons these are mostly filled shapes of any aspect ratio, so each is:

  1. rendered by Inkscape (rsvg-convert is not on Windows) at 512px tall,
  2. cropped to its drawing, centred on a square canvas with a margin
     (Lucide's 24-unit grid keeps 2 units clear; MARGIN matches that),
  3. downscaled to 24 and 32px and packed exactly as the SDK's gen_icons.py
     packs Lucide (same luminance THRESHOLD, MSB-first, 1 = transparent,
     optical centre = mean y of the drawn pixels).

Only sizes an icon already has in the header are replaced, so the shelf and
every other user of icon_<alias>_<px> pick the new art up with no code change.
Needs Inkscape and Pillow.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageFilter

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(REPO, "New Icons")
HEADER = os.path.join(REPO, "src", "apps_local", "ui", "ToyboxIcons.h")
THRESHOLD = 110  # gen_icons.py's value
MARGIN = 2 / 24  # Lucide's clear border, as a share of the icon

MAP = {
    "2048.svg": "g2048",
    "D&Diagrams.svg": "dungeon",
    "Forehead.svg": "forehead",
    "Hex.svg": "hex",
    "Insider.svg": "insider",
    "Jaipur.svg": "jaipur",
    "Knucklebones.svg": "knucklebones",
    "Murdle.svg": "murdle",
    "Picross.svg": "picross",
    "The_New_York_Times_Connections_Sports.svg": "connections",
    "Tic Tac Toe.svg": "tictactoe",
    "Wavelength.svg": "wavelength",
    "Wordle.svg": "wordle",
    "battleship.svg": "battleship",
    "checkers.svg": "checkers",
    "chess-pawn-icon.svg": "chess",
    "connect four.svg": "connectfour",
    "go.svg": "go",
    "mahjong Solitaire.svg": "mahjongsol",
    "mahjong.svg": "mahjong",
    "minesweeper.svg": "minesweeper",
    "othello.svg": "othello",
    "train tracks.svg": "traintracks",
    "yahtzee.svg": "yahtzee",
}


# Line drawings whose strokes vanish at 24-32px: thickened by this many
# target pixels before the downscale.
BOLD = {"jaipur": 1.0, "murdle": 0.8}


def inkscape():
    for c in ("inkscape", r"C:\Program Files\Inkscape\bin\inkscape.exe"):
        try:
            subprocess.run([c, "--version"], capture_output=True, check=True)
            return c
        except (OSError, subprocess.CalledProcessError):
            pass
    sys.exit("Inkscape not found")


def render(ink, svg, tmp):
    out = os.path.join(tmp, "r.png")
    subprocess.run([ink, svg, "--export-type=png", f"--export-filename={out}", "-h", "512",
                    "--export-background=white", "--export-background-opacity=1"],
                   capture_output=True, check=True)
    img = Image.open(out).convert("L")
    # crop to the drawing, then centre it on a square with the Lucide margin
    box = img.point(lambda v: 255 if v < 200 else 0).getbbox()
    if box:
        img = img.crop(box)
    side = max(img.size)
    pad = round(side * MARGIN / (1 - 2 * MARGIN))
    sq = Image.new("L", (side + 2 * pad, side + 2 * pad), 255)
    sq.paste(img, (pad + (side - img.width) // 2, pad + (side - img.height) // 2))
    return sq


def pack(img, px, bold=0.0):
    if bold:
        k = max(3, int(round(img.width / px * bold)) | 1)
        img = img.point(lambda v: 0 if v < 200 else 255).filter(ImageFilter.MinFilter(k))
    small = img.resize((px, px), Image.LANCZOS)
    pix = small.load()
    data, sy, n = [], 0, 0
    for y in range(px):
        for xb in range(0, px, 8):
            byte = 0
            for b in range(8):
                x = xb + b
                white = 1
                if x < px and pix[x, y] < THRESHOLD:
                    white, sy, n = 0, sy + y, n + 1
                byte |= white << (7 - b)
            data.append(byte)
    return data, (round(sy / n) if n else px // 2), small.point(lambda v: 0 if v < THRESHOLD else 255)


def c_array(name, data):
    rows = [", ".join(f"0x{b:02X}" for b in data[i:i + 18]) for i in range(0, len(data), 18)]
    return f"static const uint8_t {name}[] = {{\n    " + ",\n    ".join(rows) + "};"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="write a contact sheet PNG of the packed icons")
    args = ap.parse_args()
    ink = inkscape()
    raw = open(HEADER, "rb").read().decode("utf-8")
    nl = "\r\n" if "\r\n" in raw else "\n"
    h = raw.replace("\r\n", "\n")
    sheet = []
    with tempfile.TemporaryDirectory() as tmp:
        for fn, alias in MAP.items():
            svg = os.path.join(SRC, fn)
            if not os.path.exists(svg):
                sys.exit(f"missing {svg}")
            big = render(ink, svg, tmp)
            done = []
            for px in (24, 32):
                arr = f"icon_{alias}_{px}_bits"
                a_re = re.compile(r"static const uint8_t " + arr + r"\[\] = \{.*?\};", re.S)
                i_re = re.compile(r"static const freeink::Icon icon_" + alias + "_" + str(px) + r" = \{[^}]*\};")
                if not a_re.search(h):
                    continue
                data, center, mono = pack(big, px, BOLD.get(alias, 0.0))
                h = a_re.sub(lambda _m: c_array(arr, data), h, count=1)
                h, k = i_re.subn(f"static const freeink::Icon icon_{alias}_{px} = {{{px}, {px}, {center}, {arr}}};", h)
                assert k == 1, (alias, px)
                done.append(px)
                if px == 32:
                    sheet.append((alias, mono))
            h = re.sub(r"^// " + alias + r"  \([^)]*\)$", f"// {alias}  (New Icons/{fn})", h, count=1, flags=re.M)
            print(f"{alias:13s} <- {fn}  sizes {done}")
    open(HEADER, "wb").write(h.replace("\n", nl).encode("utf-8"))
    if args.preview:
        cols, cell = 8, 48
        rows = (len(sheet) + cols - 1) // cols
        out = Image.new("L", (cols * cell, rows * cell), 255)
        for i, (_, m) in enumerate(sheet):
            out.paste(m, ((i % cols) * cell + 8, (i // cols) * cell + 8))
        out.resize((out.width * 3, out.height * 3), Image.NEAREST).save(args.preview)
        print("preview", args.preview)


if __name__ == "__main__":
    main()

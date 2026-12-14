#!/usr/bin/env python3
"""
Generate the CrossRetro mark: the on-device 1-bit bitmap and the vector beside it.

docs/identity.md fixes the mark as corner brackets around a screen, and fixes
site/assets/logo.svg as the drawing of record. This script is that same shape
expressed once, at the size the panel wants, so the device and the page cannot
drift apart by hand-editing.

It emits:
  src/images/logo.svg    the mark at the device's size, for anyone who needs it
                         as vector (a README, a mock-up)
  src/images/Logo120.h   the 120x120 1-bit array BootActivity and SleepActivity
                         draw
  src/images/Logo120.png the same pixels as RGBA, which is what the user guide
                         cover is built from (scripts/generate_userguide_epub.py)

Everything here is axis-aligned, so it is rasterised exactly rather than
thresholded from an anti-aliased render. That is deliberate: the panel is 1-bit
and a rasteriser's grey edge has nowhere to go. It also means the script needs
no PIL and no cairosvg, neither of which is installed anywhere in this project.

Usage: python3 scripts/generate_logo.py [--check]
       --check exits non-zero if the files on disk are not what this would write
"""

import os
import struct
import sys
import zlib

SIZE = 120

# CrossRetro's mark: a handheld seen face on. docs/identity.md's bracket mark was
# CrossPlay's; this fork is the games build, and a Game Boy silhouette is what a
# person reads as "games" before they read a word. Everything is described once,
# in device pixels, as primitives the bitmap and the vector both draw from, so
# the two cannot drift.
#
# Each primitive is sampled at pixel centres, which keeps every axis-aligned
# edge exact and gives the round parts (buttons, the corner) a clean 1-bit edge
# with no grey for the panel to lose.

BODY = (22, 3, 98, 117)  # x0, y0, x1, y1 (exclusive)
BODY_R = 6  # three ordinary corners
BODY_R_BIG = 22  # the one swept corner, bottom right
WALL = 5  # the outline's thickness
BEZEL = (31, 13, 89, 63)
BEZEL_R = 3
BEZEL_R_BIG = 12  # the bezel echoes the swept corner
SCREEN = (39, 20, 81, 55)
DPAD_C = (43, 84)
DPAD_ARM = 11  # centre to tip
DPAD_W = 7  # bar thickness
BUTTONS = ((77, 88, 6), (89, 78, 6))  # cx, cy, r: B low, A high
PILLS = ((46, 101, 54, 104), (57, 101, 65, 104))  # select, start
SPEAKER = [((71 + 5 * i, 110), (77 + 5 * i, 104)) for i in range(3)]
SPEAKER_W = 2.6


def _rounded(x, y, box, r, r_big):
    """Point inside a rounded rectangle whose bottom-right corner is r_big."""
    x0, y0, x1, y1 = box
    if not (x0 <= x < x1 and y0 <= y < y1):
        return False
    px, py = x + 0.5, y + 0.5
    for cx, cy, rad, sx, sy in (
        (x0 + r, y0 + r, r, -1, -1),
        (x1 - r, y0 + r, r, 1, -1),
        (x0 + r, y1 - r, r, -1, 1),
        (x1 - r_big, y1 - r_big, r_big, 1, 1),
    ):
        if (px - cx) * sx > 0 and (py - cy) * sy > 0:
            return (px - cx) ** 2 + (py - cy) ** 2 <= rad * rad
    return True


def _segment(x, y, a, b, w):
    px, py = x + 0.5, y + 0.5
    (ax, ay), (bx, by) = a, b
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    qx, qy = ax + t * dx - px, ay + t * dy - py
    return qx * qx + qy * qy <= (w / 2) ** 2


def is_ink(x, y):
    """True where the mark is black."""
    inner = (BODY[0] + WALL, BODY[1] + WALL, BODY[2] - WALL, BODY[3] - WALL)
    if _rounded(x, y, BODY, BODY_R, BODY_R_BIG) and not _rounded(
        x, y, inner, BODY_R - 2, BODY_R_BIG - WALL
    ):
        return True
    if _rounded(x, y, BEZEL, BEZEL_R, BEZEL_R_BIG) and not _rounded(x, y, SCREEN, 0, 0):
        return True
    cx, cy = DPAD_C
    h = DPAD_W // 2
    if (cx - DPAD_ARM <= x < cx + DPAD_ARM and cy - h <= y < cy + h + 1) or (
        cx - h <= x < cx + h + 1 and cy - DPAD_ARM <= y < cy + DPAD_ARM
    ):
        return True
    for bx, by, r in BUTTONS:
        if (x + 0.5 - bx) ** 2 + (y + 0.5 - by) ** 2 <= r * r:
            return True
    for x0, y0, x1, y1 in PILLS:
        if x0 <= x < x1 and y0 <= y < y1:
            return True
    return any(_segment(x, y, a, b, SPEAKER_W) for a, b in SPEAKER)


def header():
    """The 1-bit array, in the orientation the framebuffer wants.

    GfxRenderer reads these arrays a quarter turn from how they are seen: the
    CrossPoint logo this replaces was stored the same way, and decoding it is
    how the transform below was established. stored(a, b) is visible(H-1-b, a).
    Bits are MSB-first and 1 is WHITE, so the mark itself is the zeroes.
    """
    packed = []
    for b in range(SIZE):
        for a0 in range(0, SIZE, 8):
            byte = 0
            for i in range(8):
                a = a0 + i
                if not is_ink(SIZE - 1 - b, a):
                    byte |= 1 << (7 - i)
            packed.append(byte)

    out = "#pragma once\n#include <cstdint>\n\n"
    out += "// The CrossRetro mark: a handheld seen face on (scripts/generate_logo.py).\n"
    out += "// Generated by scripts/generate_logo.py -- edit the script, not this file.\n"
    out += f"// Image dimensions: {SIZE}x{SIZE}\n"
    # Formatted the way clang-format would leave it: no trailing space at a line
    # break, and `};` closing the final value line. Emitting anything else means
    # the repo formatter rewrites this file and --check then calls it stale on
    # every run, with no state where both gates pass.
    rows = [packed[i : i + 19] for i in range(0, len(packed), 19)]
    body = "\n".join("    " + ", ".join(f"0x{v:02x}" for v in row) + "," for row in rows)
    out += "static const uint8_t Logo120[] = {\n" + body.rstrip(",") + "};\n"
    return out


def _rounded_path(box, r, r_big):
    x0, y0, x1, y1 = box
    return (
        f"M{x0 + r} {y0}H{x1 - r}A{r} {r} 0 0 1 {x1} {y0 + r}V{y1 - r_big}"
        f"A{r_big} {r_big} 0 0 1 {x1 - r_big} {y1}H{x0 + r}A{r} {r} 0 0 1 {x0} {y1 - r}"
        f"V{y0 + r}A{r} {r} 0 0 1 {x0 + r} {y0}Z"
    )


def svg():
    inner = (BODY[0] + WALL, BODY[1] + WALL, BODY[2] - WALL, BODY[3] - WALL)
    sx0, sy0, sx1, sy1 = SCREEN
    cx, cy = DPAD_C
    h = DPAD_W // 2
    parts = [
        f'  <path fill-rule="evenodd" d="{_rounded_path(BODY, BODY_R, BODY_R_BIG)}'
        f'{_rounded_path(inner, BODY_R - 2, BODY_R_BIG - WALL)}" />',
        f'  <path fill-rule="evenodd" d="{_rounded_path(BEZEL, BEZEL_R, BEZEL_R_BIG)}'
        f'M{sx0} {sy0}H{sx1}V{sy1}H{sx0}Z" />',
        f'  <rect x="{cx - DPAD_ARM}" y="{cy - h}" width="{2 * DPAD_ARM}" height="{DPAD_W}" />',
        f'  <rect x="{cx - h}" y="{cy - DPAD_ARM}" width="{DPAD_W}" height="{2 * DPAD_ARM}" />',
    ]
    parts += [f'  <circle cx="{bx}" cy="{by}" r="{r}" />' for bx, by, r in BUTTONS]
    parts += [f'  <rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" />' for x0, y0, x1, y1 in PILLS]
    parts += [
        f'  <path d="M{a[0]} {a[1]}L{b[0]} {b[1]}" stroke="currentColor" stroke-width="{SPEAKER_W}" stroke-linecap="round" />'
        for a, b in SPEAKER
    ]
    body = "\n".join(parts)
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SIZE} {SIZE}" role="img" aria-label="CrossRetro" fill="currentColor">
  <title>CrossRetro</title>
  <!--
    The handheld mark, drawn at the size the device panel uses so the vector and
    the 1-bit bitmap beside it are the one shape. Generated by
    scripts/generate_logo.py: edit the script, not this file.
  -->
{body}
</svg>
"""


def png():
    """The same pixels as RGBA: ink is opaque black, the rest is transparent.

    RGBA rather than 1-bit because generate_userguide_epub.py composites this
    over white through its alpha channel, and because that is what the file
    this replaces was. Hand-rolled on zlib because PIL is not installed here.
    """
    raw = bytearray()
    for y in range(SIZE):
        raw.append(0)  # PNG filter type 0 (None) for this scanline
        for x in range(SIZE):
            raw += b"\x00\x00\x00\xff" if is_ink(x, y) else b"\x00\x00\x00\x00"

    def chunk(tag, payload):
        body = tag + payload
        return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body))

    ihdr = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)  # 8-bit RGBA
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + chunk(b"IEND", b"")
    )


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    targets = {
        os.path.join(root, "src", "images", "Logo120.h"): header().encode(),
        os.path.join(root, "src", "images", "logo.svg"): svg().encode(),
        os.path.join(root, "src", "images", "Logo120.png"): png(),
    }
    if "--check" in sys.argv[1:]:
        stale = [p for p, want in targets.items() if not os.path.exists(p) or open(p, "rb").read() != want]
        for p in stale:
            print(f"stale: {os.path.relpath(p, root)}", file=sys.stderr)
        if stale:
            print("run: python3 scripts/generate_logo.py", file=sys.stderr)
            return 1
        return 0
    for path, content in targets.items():
        with open(path, "wb") as f:
            f.write(content)
        print(f"wrote {os.path.relpath(path, root)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

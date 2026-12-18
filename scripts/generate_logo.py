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
  src/network/html/assets/crosspoint-icon.svg
                         the small mark: the device web UI's tab icon and its
                         header and footer logo
  pages/favicon.svg      the small mark again, for the GitHub Pages site

Everything here is axis-aligned, so it is rasterised exactly rather than
thresholded from an anti-aliased render. That is deliberate: the panel is 1-bit
and a rasteriser's grey edge has nowhere to go. It also means the script needs
no PIL and no cairosvg, neither of which is installed anywhere in this project.

Usage: python3 scripts/generate_logo.py [--check]
       --check exits non-zero if the files on disk are not what this would write
               (the PNG by its pixels, since zlib builds compress differently)
"""

import os
import struct
import sys
import zlib

SIZE = 120

# CrossRetro's marks, both drawn from the shape lists below so the bitmap and the
# vectors cannot drift:
#
#   LARGE (120px; boot, sleep, user-guide cover): an old monitor with a game
#   pad on its glass, the pad's four arms cut with arrows so it reads as a
#   controller rather than a plus sign. Retro computer plus games.
#
#   SMALL (32-unit viewBox; the web UI's tab icon and header/footer mark, the
#   GitHub Pages tab icon): the same monitor with a `>_` prompt, because the
#   arrows blur into a cross below about 48px and the prompt does not.
#
# A shape list is drawn in order: ("add", shape) inks, ("cut", shape) clears.
# Shapes: ("rrect", x0, y0, x1, y1, r) with exclusive x1/y1, and
# ("poly", [(x, y), ...]). The bitmap samples every shape at pixel centres, so
# edges are exact and round parts get a clean 1-bit edge with no grey.


def _arrow_pad(cx, cy, arm, w):
    h = w / 2
    t = h - 2  # arrowhead half-width
    o = arm - 3  # arrow tip, from the centre
    b = o - t - 1  # arrowhead base
    return [
        ("add", ("rrect", cx - arm, cy - h, cx + arm + 1, cy + h + 1, 0)),
        ("add", ("rrect", cx - h, cy - arm, cx + h + 1, cy + arm + 1, 0)),
        ("cut", ("poly", [(cx + 0.5, cy - o), (cx - t, cy - b), (cx + t + 1, cy - b)])),
        ("cut", ("poly", [(cx + 0.5, cy + o + 1), (cx - t, cy + b + 1), (cx + t + 1, cy + b + 1)])),
        ("cut", ("poly", [(cx - o, cy + 0.5), (cx - b, cy - t), (cx - b, cy + t + 1)])),
        ("cut", ("poly", [(cx + o + 1, cy + 0.5), (cx + b + 1, cy - t), (cx + b + 1, cy + t + 1)])),
        ("cut", ("rrect", cx - 2, cy - 2, cx + 3, cy + 3, 0)),
    ]


LARGE = [
    ("add", ("rrect", 12, 10, 109, 87, 10)),  # the monitor's case
    ("cut", ("rrect", 19, 17, 102, 80, 16)),  # its bulging glass
    ("add", ("poly", [(48, 87), (73, 87), (79, 99), (42, 99)])),  # neck
    ("add", ("rrect", 28, 98, 93, 109, 3)),  # foot
] + _arrow_pad(60, 48, 22, 16)

SMALL_SIZE = 32
SMALL = [
    ("add", ("rrect", 2, 3, 30, 24, 3)),
    ("cut", ("rrect", 4.5, 5.5, 27.5, 21.5, 4)),
    ("add", ("poly", [(7.5, 8.6), (13.2, 13.5), (7.5, 18.4), (7.5, 16.0), (10.4, 13.5), (7.5, 11.0)])),  # >
    ("add", ("rrect", 14, 16.2, 21, 18.4, 0)),  # _
    ("add", ("poly", [(13, 24), (19, 24), (20.5, 27.2), (11.5, 27.2)])),
    ("add", ("rrect", 8, 27, 24, 29.6, 1)),
]


def _in_rrect(px, py, x0, y0, x1, y1, r):
    if not (x0 <= px < x1 and y0 <= py < y1):
        return False
    if r <= 0:
        return True
    cx = min(max(px, x0 + r), x1 - r)
    cy = min(max(py, y0 + r), y1 - r)
    return (px - cx) ** 2 + (py - cy) ** 2 <= r * r


def _in_poly(px, py, pts):
    inside = False
    j = len(pts) - 1
    for i in range(len(pts)):
        (xi, yi), (xj, yj) = pts[i], pts[j]
        if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside


def _hit(shape, px, py):
    if shape[0] == "rrect":
        return _in_rrect(px, py, *shape[1:])
    return _in_poly(px, py, shape[1])


def ink(shapes, x, y):
    px, py = x + 0.5, y + 0.5
    on = False
    for op, shape in shapes:
        if _hit(shape, px, py):
            on = op == "add"
    return on


def is_ink(x, y):
    """True where the large mark is black."""
    return ink(LARGE, x, y)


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
    out += "// The CrossRetro mark: a monitor with a game pad on it (scripts/generate_logo.py).\n"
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


def _svg_shape(shape, fill):
    if shape[0] == "rrect":
        x0, y0, x1, y1, r = shape[1:]
        return f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="{r}" fill="{fill}" />'
    pts = " ".join(f"{x},{y}" for x, y in shape[1])
    return f'<polygon points="{pts}" fill="{fill}" />'


def _svg_body(shapes, size):
    """Adds paint white into a mask and cuts paint black, so a cut shows
    whatever is behind the mark rather than a guessed background colour."""
    lines = [f"    {_svg_shape(sh, 'white' if op == 'add' else 'black')}" for op, sh in shapes]
    return (
        '  <mask id="m" maskUnits="userSpaceOnUse">\n'
        + "\n".join(lines)
        + f'\n  </mask>\n  <rect width="{size}" height="{size}" fill="currentColor" mask="url(#m)" />'
    )


def svg():
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SIZE} {SIZE}" role="img" aria-label="CrossRetro">
  <title>CrossRetro</title>
  <!--
    The large mark (monitor and arrowed game pad), drawn at the size the device
    panel uses so the vector and the 1-bit bitmap beside it are the one shape.
    Generated by scripts/generate_logo.py: edit the script, not this file.
  -->
{_svg_body(LARGE, SIZE)}
</svg>
"""


def small_svg(note):
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SMALL_SIZE} {SMALL_SIZE}" role="img" aria-label="CrossRetro">
  <title>CrossRetro</title>
  <!--
    The small mark (monitor and prompt): {note}
    Generated by scripts/generate_logo.py: edit the script, not this file.
  -->
  <style>
    :root {{ color: #111110 }}
    @media (prefers-color-scheme: dark) {{ :root {{ color: #faf9f6 }} }}
  </style>
{_svg_body(SMALL, SMALL_SIZE)}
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


def png_content(data):
    """What a PNG shows, not how it was compressed: its chunks in order, with
    the image data decompressed. zlib builds differ in the bytes they write at
    the same level (Python 3.14 on Windows ships zlib-ng, which wrote this logo
    in 483 bytes where Linux's zlib writes 493), so comparing the files' bytes
    called the logo stale on one machine and current on another. None for a
    file that is not a well-formed PNG, so a damaged one still fails the check.
    """
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        return None
    chunks, idat, at = [], b"", 8
    try:
        while at < len(data):
            (length,) = struct.unpack(">I", data[at : at + 4])
            body = data[at + 4 : at + 8 + length]
            (crc,) = struct.unpack(">I", data[at + 8 + length : at + 12 + length])
            if len(body) != 4 + length or zlib.crc32(body) != crc:
                return None
            tag, payload = body[:4], body[4:]
            if tag == b"IDAT":
                idat += payload
                if not chunks or chunks[-1] != (b"IDAT", None):
                    chunks.append((b"IDAT", None))
            else:
                chunks.append((tag, payload))
            at += 12 + length
        return chunks, zlib.decompress(idat)
    except (struct.error, zlib.error):
        return None


def current(path, want):
    """Whether the file on disk is what this script would write."""
    if not os.path.exists(path):
        return False
    with open(path, "rb") as f:
        have = f.read()
    if path.endswith(".png"):
        return png_content(have) is not None and png_content(have) == png_content(want)
    return have == want


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    targets = {
        os.path.join(root, "src", "images", "Logo120.h"): header().encode(),
        os.path.join(root, "src", "images", "logo.svg"): svg().encode(),
        os.path.join(root, "src", "images", "Logo120.png"): png(),
        os.path.join(root, "src", "network", "html", "assets", "crosspoint-icon.svg"): small_svg(
            "the device web UI's tab icon and its header and footer mark. The file keeps upstream's "
            "name because the web server and every page ask for it by that path."
        ).encode(),
        os.path.join(root, "pages", "favicon.svg"): small_svg("the GitHub Pages site's tab icon.").encode(),
    }
    if "--check" in sys.argv[1:]:
        stale = [p for p, want in targets.items() if not current(p, want)]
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

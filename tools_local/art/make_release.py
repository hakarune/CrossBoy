#!/usr/bin/env python3
"""Lay out the assets of CrossRetro's art release from a prepared card.

Reading Quest and PET can download their art over Wi-Fi from a GitHub release
of this repository (src/apps_local/art/ArtDownloadActivity.h holds the URL).
This script turns the two card folders into that release's files:

    python tools_local/art/make_release.py --card E:/ --out dist/art-1

reads <card>/apps/reading-adventure-v2/ (from tools_local/quest/pack_sd.py) and
<card>/apps/pet-v2/ (from tools_local/pet/fetch_art.py), whichever exist, and
writes to --out:

  art.txt              one line per file: <pack> <name> <bytes> <crc32>
  quest-<name>         each Reading Quest file
  pet-<name>           each PET file

then prints the gh command that publishes them. Upload is left to you. The
art is CrossNext's (MIT, https://github.com/manuelx900/CrossNext); the release
notes it prints credit it. Names follow the firmware's rules (ArtManifest.h):
letters, digits, '.', '_' and '-', so a folder with anything else stops here.
"""
import argparse
import os
import re
import shutil
import sys
import zlib

PACKS = (("quest", "apps/reading-adventure-v2"), ("pet", "apps/pet-v2"))
SAFE = re.compile(r"^[A-Za-z0-9_\-][A-Za-z0-9._\-]{0,46}$")
MAX_FILES = 96
MAX_LIST = 8192


def crc32_file(path):
    crc = 0
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            crc = zlib.crc32(block, crc)
    return crc & 0xFFFFFFFF


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--card", required=True, help="card root, or a staging folder laid out like one")
    ap.add_argument("--out", required=True, help="empty folder for the release assets")
    ap.add_argument("--tag", default="art-1", help="release tag the firmware points at (default art-1)")
    args = ap.parse_args()

    lines = ["# CrossRetro art, release " + args.tag, "# <pack> <name> <bytes> <crc32>"]
    copies = []
    totals = {}
    for pack, folder in PACKS:
        src = os.path.join(args.card, folder)
        if not os.path.isdir(src):
            print(f"skip {pack}: no {src}")
            continue
        for name in sorted(os.listdir(src)):
            path = os.path.join(src, name)
            if not os.path.isfile(path):
                continue
            if not SAFE.match(name):
                sys.exit(f"{path}: the firmware cannot take this file name")
            size = os.path.getsize(path)
            if size == 0 or size > 0xFFFFFFFF:
                sys.exit(f"{path}: size {size} is out of range")
            lines.append(f"{pack} {name} {size} {crc32_file(path):08x}")
            copies.append((path, f"{pack}-{name}"))
            totals[pack] = totals.get(pack, 0) + size
    if not copies:
        sys.exit("no art found under --card")
    if len(copies) > MAX_FILES:
        sys.exit(f"{len(copies)} files; the firmware takes at most {MAX_FILES}")
    text = "\n".join(lines) + "\n"
    if len(text.encode()) > MAX_LIST:
        sys.exit("art.txt is larger than the firmware reads")

    os.makedirs(args.out, exist_ok=True)
    if os.listdir(args.out):
        sys.exit(f"{args.out} is not empty")
    for path, asset in copies:
        shutil.copyfile(path, os.path.join(args.out, asset))
    with open(os.path.join(args.out, "art.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write(text)

    for pack, total in totals.items():
        print(f"{pack}: {total / 1048576:.1f} MB")
    print(f"wrote {len(copies)} files and art.txt to {args.out}")
    print()
    print("To publish (this uploads to GitHub; run it yourself):")
    print(f'  gh release create {args.tag} -R hakarune/CrossRetro --title "Art for Reading Quest and PET" '
          f'--notes "Art packs the firmware downloads on request. Artwork by CrossNext '
          f'(MIT, https://github.com/manuelx900/CrossNext)." {args.out.rstrip("/\\")}/*')


if __name__ == "__main__":
    main()

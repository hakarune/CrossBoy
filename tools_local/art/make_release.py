#!/usr/bin/env python3
"""Lay out the assets of CrossRetro's art release from a prepared card.

Reading Quest and PET can download their art over Wi-Fi from a GitHub release
of this repository (src/apps_local/art/ArtDownloadActivity.h holds the URL).
This script turns the two card folders into that release's files:

    python tools_local/art/make_release.py --card E:/ --out dist/art-2

reads <card>/apps/reading-adventure-v2/ (from tools_local/quest/pack_sd.py) and
<card>/apps/pet-v2/ (from tools_local/pet/fetch_art.py), whichever exist, and
writes to --out:

  art.txt              one line per pack: <pack> art.zip <bytes> <crc32>
  quest-art.zip        Reading Quest's folder, zipped
  pet-art.zip          PET's folder, zipped

The device downloads its pack's zip, unpacks it into the app's folder and
deletes it. Entries are the folder's files with no folder in their names,
because the device refuses anything else.

then prints the gh command that publishes them. Upload is left to you. The
art is CrossNext's (MIT, https://github.com/manuelx900/CrossNext); the release
notes it prints credit it. Names follow the firmware's rules (ArtManifest.h):
letters, digits, '.', '_' and '-', so a folder with anything else stops here.
"""
import argparse
import os
import re
import sys
import zipfile
import zlib

PACKS = (("quest", "apps/reading-adventure-v2"), ("pet", "apps/pet-v2"))
SAFE = re.compile(r"^[A-Za-z0-9_\-][A-Za-z0-9._\-]{0,46}$")
MAX_ENTRIES = 512  # kMaxZipEntries in ArtDownloadActivity.cpp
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
    ap.add_argument("--tag", default="art-2", help="release tag the firmware points at (default art-2)")
    args = ap.parse_args()

    found = []
    for pack, folder in PACKS:
        src = os.path.join(args.card, folder)
        if not os.path.isdir(src):
            print(f"skip {pack}: no {src}")
            continue
        names = []
        for name in sorted(os.listdir(src)):
            path = os.path.join(src, name)
            if os.path.isdir(path):
                sys.exit(f"{path}: a folder; the device unpacks plain files only")
            if not SAFE.match(name):
                sys.exit(f"{path}: the firmware cannot take this file name")
            names.append(name)
        if not names:
            continue
        if len(names) > MAX_ENTRIES:
            sys.exit(f"{src}: {len(names)} files; the firmware unpacks at most {MAX_ENTRIES}")
        found.append((pack, src, names))
    if not found:
        sys.exit("no art found under --card")

    os.makedirs(args.out, exist_ok=True)
    if os.listdir(args.out):
        sys.exit(f"{args.out} is not empty")
    lines = ["# CrossRetro art, release " + args.tag, "# <pack> <name> <bytes> <crc32>"]
    for pack, src, names in found:
        zpath = os.path.join(args.out, f"{pack}-art.zip")
        # No zip64: the firmware's reader takes classic zips, which is all
        # a few dozen files under 4 GB need.
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED, allowZip64=False, compresslevel=9) as z:
            for name in names:
                z.write(os.path.join(src, name), arcname=name)
        size = os.path.getsize(zpath)
        lines.append(f"{pack} art.zip {size} {crc32_file(zpath):08x}")
        raw = sum(os.path.getsize(os.path.join(src, n)) for n in names)
        print(f"{pack}: {len(names)} files, {raw / 1048576:.1f} MB, zipped to {size / 1048576:.1f} MB")
    text = "\n".join(lines) + "\n"
    if len(text.encode()) > MAX_LIST:
        sys.exit("art.txt is larger than the firmware reads")
    with open(os.path.join(args.out, "art.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write(text)
    print(f"wrote art.txt and {len(found)} zips to {args.out}")
    print()
    print("To publish (this uploads to GitHub; run it yourself):")
    print(f'  gh release create {args.tag} -R hakarune/CrossRetro --title "Art for Reading Quest and PET" --prerelease '
          f'--notes "Art packs the firmware downloads on request. Artwork by CrossNext '
          f'(MIT, https://github.com/manuelx900/CrossNext)." {args.out.rstrip("/\\")}/*')


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Lay out PET's art pack for a microSD card.

PET draws its companion from six CNART003 packs under /apps/pet-v2/ on the
card. They come from CrossNext (MIT, https://github.com/manuelx900/CrossNext),
in the CrossNext-Resources.zip asset of its 2.1.0 release, about 192 MB. The
art is not in this repository.

    python tools_local/pet/fetch_art.py --out <card root>
    python tools_local/pet/fetch_art.py --zip CrossNext-Resources.zip --out <card root>

With no --zip it downloads the asset. Either way the zip and each of the six
files must match the hashes below, so a different release fails here rather
than on the device. Only the six files are written, to <out>/apps/pet-v2/;
nothing else in the zip is extracted. host-tests/pet/test_art_pack.cpp checks
the result against PET's own counts (set PET_ART_DIR to <out>/apps/pet-v2).
"""
import argparse
import hashlib
import os
import sys
import tempfile
import urllib.request
import zipfile

RELEASE_URL = "https://github.com/manuelx900/CrossNext/releases/download/2.1.0/CrossNext-Resources.zip"
ZIP_SHA256 = "c14127fc21a94e1aae34abf425b8f65c096b5271eeaeac0cbe2f6ec72df375d4"
FILES = {
    "graphics.bin": "32b222bc21f06dc2bd9c8edbd057b7cd0cda01d044e9e64cac668cbe2b2c8d63",
    "home.bin": "e0b961dbb7e8131bf9c256a83142a13cf7bd7d4df961b98468d363b0283fdd35",
    "habitat.bin": "58993e56d76b43f1788da45676081981cc73c28f67349cc83e0ea5581230c1da",
    "breathing.bin": "7f60da779699cb82840d73a97c39144914253a0db7bcc2a63706d810c02985b7",
    "farewell.bin": "e198a284f4d64c082bbe282cf2d47b412d6c0abda131c1ecd9af51890f78ede1",
    "collection.bin": "1b937934ec246f44b105c8f9eff75a6a85bdbfd0d7c2459c9e777179f852b2ba",
}
PREFIX = "apps/pet-v2/"


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--zip", help="an already downloaded CrossNext-Resources.zip")
    ap.add_argument("--out", required=True, help="card root (or a staging folder laid out like one)")
    args = ap.parse_args()

    tmp = None
    zip_path = args.zip
    if not zip_path:
        tmp = tempfile.mkdtemp(prefix="pet-art-")
        zip_path = os.path.join(tmp, "CrossNext-Resources.zip")
        print(f"downloading {RELEASE_URL} (about 192 MB)")
        urllib.request.urlretrieve(RELEASE_URL, zip_path)

    if sha256_file(zip_path) != ZIP_SHA256:
        sys.exit(f"{zip_path}: not the CrossNext 2.1.0 resources zip this PET was checked against")

    dest = os.path.join(args.out, *PREFIX.strip("/").split("/"))
    os.makedirs(dest, exist_ok=True)
    with zipfile.ZipFile(zip_path) as z:
        for name, digest in FILES.items():
            # Exact member names only: nothing from the zip chooses a path.
            data = z.read(PREFIX + name)
            if hashlib.sha256(data).hexdigest() != digest:
                sys.exit(f"{name}: hash mismatch")
            with open(os.path.join(dest, name), "wb") as f:
                f.write(data)
            print(f"wrote {os.path.join(dest, name)} ({len(data)} bytes)")

    if tmp:
        os.remove(zip_path)
        os.rmdir(tmp)
    print(f"copy {os.path.join(args.out, 'apps')} to the card root, so the files sit in /apps/pet-v2/")


if __name__ == "__main__":
    main()

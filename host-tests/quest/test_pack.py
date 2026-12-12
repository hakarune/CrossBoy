#!/usr/bin/env python3
"""Checks tools_local/quest/pack_sd.py against what the firmware reads.

test_card.cpp builds both card formats by hand and runs the firmware's parser
over them; this runs the tool's packers and reads the result back by the same
layout, so neither side can change the format alone. It also checks the
generated QuestTextIds.h still lists exactly the strings the Quest's sources
name: a stale header would make every text pack load the wrong string.
No CrossNext checkout is needed.
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools_local/quest"))
import pack_sd  # noqa: E402


def check_art():
    cover = bytes(range(256)) * (pack_sd.COVER_W * pack_sd.COVER_H // 4 // 256) + bytes(
        pack_sd.COVER_W * pack_sd.COVER_H // 4 % 256)
    keepsakes = [(96, 96, -2, bytes([i]) * pack_sd.icon_bytes(96, 96)) for i in range(3)]
    actions = [("CAMPAIGN", 30, 20, 1, bytes([0xAA]) * pack_sd.icon_bytes(30, 20))]
    pack = pack_sd.pack_art([cover, cover], keepsakes, actions)
    assert pack[:8] == pack_sd.ART_MAGIC
    (count,) = struct.unpack_from("<I", pack, 8)
    assert count == 6
    entries = [pack_sd.ART_ENTRY.unpack_from(pack, 12 + 16 * i) for i in range(count)]
    w, h, oy, bpp, _, off, size = entries[0]
    assert (w, h, oy, bpp) == (176, 112, 0, 2) and pack[off:off + size] == cover
    w, h, oy, bpp, _, off, size = entries[3]
    assert (w, h, oy, bpp) == (96, 96, -2, 1) and pack[off:off + size] == keepsakes[1][3]
    w, h, oy, bpp, _, off, size = entries[5]
    # Rows pad to whole bytes: 30 pixels take 4 bytes.
    assert (w, h, bpp, size) == (30, 20, 1, 4 * 20) and off + size == len(pack)
    print("pack_sd art: header, entry table, offsets and padding round-trip")


def check_text():
    ids = ["STR_A", "STR_B", "STR_C", "STR_D"]
    strings = {"STR_A": "Hola", "STR_B": "Niño\n\"x\"", "STR_C": "Hola"}
    pack = pack_sd.pack_text(ids, strings, {"STR_D": "Fallback"})
    assert pack[:8] == pack_sd.TEXT_MAGIC
    count, digest = struct.unpack_from("<II", pack, 8)
    assert count == 4 and digest == pack_sd.ids_hash(ids)
    offsets = struct.unpack_from("<4I", pack, 16)
    blob = pack[16 + 16:]
    read = [blob[o:blob.index(b"\0", o)].decode() for o in offsets]
    assert read == ["Hola", "Niño\n\"x\"", "Hola", "Fallback"]
    assert offsets[0] == offsets[2]  # identical strings share one copy
    assert pack_sd.unescape(r'a\nb\"c\\d') == 'a\nb"c\\d'
    # The firmware's FNV-1a (questreading::checksum) of "a", the same function.
    assert pack_sd.ids_hash(["a"]) == 0xE40C292C
    print("pack_sd text: lookup, fallback, sharing, escapes and ids hash round-trip")


def check_headers():
    source = (pack_sd.QUEST_SRC / "QuestTextIds.h").read_text("utf-8")
    listed = re.findall(r"^\s+(STR_[A-Z0-9_]+),?$", source, re.M)
    used = pack_sd.used_ids()
    assert listed == used, "QuestTextIds.h is stale: run pack_sd.py --write-headers"
    count = int(re.search(r"kCount = (\d+);", source).group(1))
    digest = int(re.search(r"kIdsHash = 0x([0-9A-F]+)u;", source).group(1), 16)
    assert count == len(used) and digest == pack_sd.ids_hash(used)
    art = (pack_sd.QUEST_SRC / "QuestCardArtIndex.h").read_text("utf-8")
    nums = {k: int(v) for k, v in re.findall(r"\b(k\w+) = (\d+)", art)}
    assert nums["kCoverCount"] == pack_sd.COVER_COUNT and nums["kKeepsakes"] == nums["kCovers"] + nums["kCoverCount"]
    assert nums["kActions"] == nums["kKeepsakes"] + nums["kKeepsakeCount"]
    print(f"Generated headers: {len(used)} strings and the art index match the sources")


check_art()
check_text()
check_headers()

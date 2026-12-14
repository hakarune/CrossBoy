#!/usr/bin/env python3
"""Build Reading Quest's microSD folder from a CrossNext checkout.

CrossRetro ships Reading Quest's code; its artwork and its words live on the card
so they cost no flash. Everything here is read from a CrossNext checkout
(https://github.com/manuelx900/CrossNext, branch `xteink`, MIT): the art
sources are about 1.2 GB of PNGs, which is why they are not copied into this
repository.

    python tools_local/quest/pack_sd.py --crossnext ../CrossNext --out E:/

writes, under <out>/apps/reading-adventure-v2/:

  graphics.bin story.bin rewards.bin guardians.bin bestiary-outfits.bin
  celebrations.bin + manifests   CrossNext's own packs, built by CrossNext's
                                 tools_local/quest builders, unchanged.
  crossretro-art.bin               the bitmaps CrossNext compiles into flash:
                                 saga covers, keepsakes and action icons.
  text-<bcp47>.bin               every string the Quest shows, one file per
                                 language CrossNext translates.

--skip-crossnext-packs writes only the two CrossRetro files (seconds, not
minutes). --write-headers regenerates the firmware headers that must agree with
these files (QuestTextIds.h, QuestCardArtIndex.h); run it after changing which
strings the Quest uses. docs/apps/reading-quest.md documents both formats.
"""
import argparse
import importlib.util
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QUEST_SRC = ROOT / "src/apps_local/quest"
CARD_DIR = "apps/reading-adventure-v2"

ART_MAGIC = b"CBQART01"
TEXT_MAGIC = b"CBQTXT01"
ART_ENTRY = struct.Struct("<HHhBBII")  # w, h, opticalY, bpp, reserved, offset, bytes
COVER_W, COVER_H, COVER_COUNT = 176, 112, 12


# --- Reading CrossNext's generated headers -----------------------------------

def _bytes_of(body):
    return bytes(int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", body))


def parse_arrays(text):
    """name -> bytes for every `inline constexpr uint8_t name[] = {...};`."""
    out = {}
    for m in re.finditer(r"inline constexpr uint8_t (\w+)\[\]\s*=\s*\{(.*?)\};", text, re.S):
        out[m.group(1)] = _bytes_of(m.group(2))
    return out


def parse_icons(text):
    """Ordered [(name, w, h, opticalY, bitsName)] for freeink::Icon constants."""
    pattern = r"inline constexpr freeink::Icon (\w+)\s*=\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(-?\d+)\s*,\s*(\w+)\s*\}"
    return [(m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), m.group(5))
            for m in re.finditer(pattern, text)]


def icon_bytes(w, h):
    return (w + 7) // 8 * h


def load_art(crossnext):
    quest = Path(crossnext) / "src/apps_local/quest"
    covers_text = (quest / "QuestSagaCovers.h").read_text("utf-8")
    keep_text = (quest / "QuestKeepsakeBitmaps.h").read_text("utf-8")
    action_text = (quest / "QuestActionIcons.h").read_text("utf-8")

    arrays = parse_arrays(covers_text)
    covers = [arrays[f"cover{i}"] for i in range(COVER_COUNT)]
    for i, c in enumerate(covers):
        if len(c) != COVER_W * COVER_H // 4:
            raise ValueError(f"cover{i}: {len(c)} bytes, expected {COVER_W * COVER_H // 4}")

    keep_arrays = parse_arrays(keep_text)
    keep_icons = {name: (w, h, oy, bits) for name, w, h, oy, bits in parse_icons(keep_text)}
    items = re.search(r"ITEMS\[\]\s*=\s*\{(.*?)\};", keep_text, re.S).group(1)
    item_names = re.findall(r"&(\w+)", items)
    request = [int(v) for v in re.findall(r"\d+", re.search(r"REQUEST_ITEM\[\]\s*=\s*\{(.*?)\};", keep_text, re.S).group(1))]
    keepsakes = []
    for name in item_names:
        w, h, oy, bits = keep_icons[name]
        data = keep_arrays[bits]
        if len(data) != icon_bytes(w, h):
            raise ValueError(f"{name}: {len(data)} bytes for {w}x{h}")
        keepsakes.append((w, h, oy, data))
    if max(request) >= len(keepsakes):
        raise ValueError("REQUEST_ITEM points past ITEMS")

    action_arrays = parse_arrays(action_text)
    actions = []
    for name, w, h, oy, bits in parse_icons(action_text):
        data = action_arrays[bits]
        if len(data) != icon_bytes(w, h):
            raise ValueError(f"{name}: {len(data)} bytes for {w}x{h}")
        actions.append((name, w, h, oy, data))
    return covers, keepsakes, request, actions


def pack_art(covers, keepsakes, actions):
    """CBQART01: magic, u32 count, count x 16-byte entries, then the data."""
    entries = [(COVER_W, COVER_H, 0, 2, c) for c in covers]
    entries += [(w, h, oy, 1, d) for w, h, oy, d in keepsakes]
    entries += [(w, h, oy, 1, d) for _, w, h, oy, d in actions]
    head = len(ART_MAGIC) + 4 + ART_ENTRY.size * len(entries)
    table, blob = bytearray(), bytearray()
    for w, h, oy, bpp, data in entries:
        table += ART_ENTRY.pack(w, h, oy, bpp, 0, head + len(blob), len(data))
        blob += data
    return ART_MAGIC + struct.pack("<I", len(entries)) + bytes(table) + bytes(blob)


# --- Strings -----------------------------------------------------------------

YAML_KEY = re.compile(r'^([A-Za-z_]\w*)\s*:\s*"(.*)"\s*$')


def unescape(raw):
    out, i = [], 0
    while i < len(raw):
        c = raw[i]
        if c == "\\" and i + 1 < len(raw):
            n = raw[i + 1]
            out.append({"n": "\n", "\\": "\\", '"': '"'}.get(n, "\\" + n))
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def read_yaml(path):
    data = {}
    for line in Path(path).read_text("utf-8").splitlines():
        m = YAML_KEY.match(line.strip())
        if m:
            data[m.group(1)] = unescape(m.group(2))
    return data


def used_ids(source=QUEST_SRC):
    """Every STR_ token the Quest's sources name, sorted: the text table order."""
    ids = set()
    for path in sorted(source.rglob("*")):
        if path.suffix in (".h", ".cpp") and path.name != "QuestTextIds.h":
            ids.update(re.findall(r"\bSTR_[A-Z0-9_]+\b", path.read_text("utf-8")))
    return sorted(ids)


def ids_hash(ids):
    """FNV-1a over the ids joined by NUL: a pack built for other ids is refused."""
    h = 0x811C9DC5
    for b in "\0".join(ids).encode():
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def pack_text(ids, strings, fallback):
    """CBQTXT01: magic, u32 count, u32 idsHash, u32 offsets[count], NUL-ended blob."""
    blob, offsets, seen = bytearray(), [], {}
    for key in ids:
        value = strings.get(key) or fallback.get(key, "")
        raw = value.encode("utf-8") + b"\0"
        if raw not in seen:  # identical strings share one copy
            seen[raw] = len(blob)
            blob += raw
        offsets.append(seen[raw])
    return (TEXT_MAGIC + struct.pack("<II", len(ids), ids_hash(ids)) +
            struct.pack(f"<{len(ids)}I", *offsets) + bytes(blob))


def load_languages(crossnext):
    """[(bcp47, strings)] for every CrossNext translation, English first."""
    folder = Path(crossnext) / "lib/I18n/translations"
    langs = []
    for path in sorted(folder.glob("*.yaml")):
        data = read_yaml(path)
        tag = data.get("_bcp47")
        if tag:
            langs.append((tag, data))
    langs.sort(key=lambda item: item[0] != "en")
    if not langs or langs[0][0] != "en":
        raise ValueError("CrossNext english.yaml not found")
    return langs


# --- Firmware headers --------------------------------------------------------

def write_headers(ids, keepsakes, request, actions):
    names = ",\n  ".join(ids)
    (QUEST_SRC / "QuestTextIds.h").write_text(
        "#pragma once\n// Generated by tools_local/quest/pack_sd.py --write-headers. Do not edit.\n"
        "// The order of every string in /apps/reading-adventure-v2/text-<lang>.bin.\n"
        "#include <cstdint>\n\n"
        f"enum class QStr : uint16_t {{\n  {names}\n}};\n\n"
        "namespace questtext {\n"
        f"inline constexpr uint32_t kCount = {len(ids)};\n"
        f"inline constexpr uint32_t kIdsHash = 0x{ids_hash(ids):08X}u;\n"
        "}  // namespace questtext\n", "utf-8", newline="\n")
    req = ",".join(str(v) for v in request)
    action_lines = "\n".join(f"inline constexpr unsigned {name.upper()} = {i};" for i, (name, *_) in enumerate(actions))
    (QUEST_SRC / "QuestCardArtIndex.h").write_text(
        "#pragma once\n// Generated by tools_local/quest/pack_sd.py --write-headers. Do not edit.\n"
        "// Where each picture sits in /apps/reading-adventure-v2/crossretro-art.bin.\n"
        "#include <cstdint>\n\nnamespace questcard {\n"
        f"inline constexpr unsigned kCovers = 0, kCoverCount = {COVER_COUNT};\n"
        f"inline constexpr unsigned kKeepsakes = {COVER_COUNT}, kKeepsakeCount = {len(keepsakes)};\n"
        f"inline constexpr unsigned kActions = {COVER_COUNT + len(keepsakes)}, kActionCount = {len(actions)};\n"
        f"inline constexpr unsigned kEntries = kActions + kActionCount;\n"
        f"// The keepsake each request rewards (CrossNext's REQUEST_ITEM).\n"
        f"inline constexpr uint8_t kRequestKeepsake[] = {{{req}}};\n"
        "namespace actionid {\n" + action_lines + "\n}  // namespace actionid\n"
        "}  // namespace questcard\n", "utf-8", newline="\n")


# --- CrossNext's own packs ----------------------------------------------------

def build_crossnext_packs(crossnext, folder):
    crossnext = Path(crossnext).resolve()

    def module(name, rel):
        path = crossnext / rel
        if str(path.parent) not in sys.path:
            sys.path.insert(0, str(path.parent))
        spec = importlib.util.spec_from_file_location(name, path)
        result = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(result)
        return result

    module("quest_pack", "tools_local/quest/build_resource_pack.py").build(folder / "graphics.bin")
    module("quest_story_pack", "tools_local/quest/build_story_art.py").build(folder / "story.bin")
    module("quest_milestones", "tools_local/quest/build_milestone_art.py").build(folder)
    module("quest_expansion_pack", "tools_local/quest/build_expansion_art.py").build(folder)
    module("quest_bestiary_outfits", "tools_local/quest/build_bestiary_outfits.py").build(folder)
    module("quest_hunt_bounds", "tools_local/quest/build_hunt_bounds.py").build(folder, check=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--crossnext", type=Path, required=True, help="CrossNext checkout (branch xteink)")
    parser.add_argument("--out", type=Path, help="card root to write apps/reading-adventure-v2/ under")
    parser.add_argument("--skip-crossnext-packs", action="store_true")
    parser.add_argument("--write-headers", action="store_true")
    args = parser.parse_args(argv)

    covers, keepsakes, request, actions = load_art(args.crossnext)
    ids = used_ids()
    if args.write_headers:
        write_headers(ids, keepsakes, request, actions)
        print(f"headers: {len(ids)} strings, {len(keepsakes)} keepsakes, {len(actions)} action icons")
    if not args.out:
        return 0
    folder = args.out / CARD_DIR
    folder.mkdir(parents=True, exist_ok=True)
    if not args.skip_crossnext_packs:
        build_crossnext_packs(args.crossnext, folder)
    art = pack_art(covers, keepsakes, actions)
    (folder / "crossretro-art.bin").write_bytes(art)
    print(f"crossretro-art.bin: {len(art)} bytes")
    langs = load_languages(args.crossnext)
    english = langs[0][1]
    missing = [key for key in ids if key not in english]
    if missing:
        raise SystemExit(f"{len(missing)} strings missing from CrossNext english.yaml, e.g. {missing[:3]}")
    for tag, strings in langs:
        data = pack_text(ids, strings, english)
        (folder / f"text-{tag}.bin").write_bytes(data)
    print(f"text-*.bin: {len(langs)} languages, English {len(pack_text(ids, english, english))} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())

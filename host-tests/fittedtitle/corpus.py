#!/usr/bin/env python3
"""Emit the corpora this suite walks, DERIVED from where they really live.

One corpus cannot be reached from the test's own C++: the link game titles are
one string per game Activity header. Everything else the test
calls directly (forehead::kCategories, toybattle::terrainAt, the dungeon guide
and Connections' own formatDate), because a corpus copied into a test is a
corpus that stops matching the app the day somebody adds a game.

    host-tests/fittedtitle/corpus.py <out.h>

"""

import os
import pathlib
import re
import struct
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[1]


def c_string(s):
    """A C string literal of the UTF-8 BYTES, escaped in three-digit octal.

    Bytes, because a title is handed to the app as UTF-8 and the fold that
    cleans it up runs on bytes. Octal, because \\x eats every hex digit that
    follows it: "GPT\\u20115.6" came out as \\x20115 -- one escape, out of
    range, and the build stopped. \\ooo stops after three digits and cannot.
    """
    out = []
    for byte in s.encode("utf-8"):
        ch = chr(byte)
        if ch == '"':
            out.append('\\"')
        elif ch == "\\":
            out.append("\\\\")
        elif 0x20 <= byte < 0x7F:
            out.append(ch)
        else:
            out.append("\\%03o" % byte)
    return '"%s"' % "".join(out)


def link_titles():
    """Every game that can show the link screen, from its own Activity header."""
    found = []
    pattern = re.compile(r'linkGameTitle\(\)\s*const\s*override\s*\{\s*return\s*"([^"]*)"')
    for path in sorted((REPO / "src" / "apps_local").rglob("*.h")):
        for m in pattern.finditer(path.read_text(encoding="utf-8", errors="replace")):
            found.append(m.group(1))
    return sorted(set(found))


def hn_headlines():
    """Real Hacker News headlines, from the front page the emulator ships.

    Thirty of them, captured from the live API, and the only corpus here that is
    somebody else's prose rather than the fork's own strings -- which is exactly
    what the reader's band carries. They are stored RAW; the test folds them
    with utf8FoldTypography the way the article reader does on the way in, so
    the curly quotes and the dash family are handled by the real function.
    """
    import json

    path = REPO / "tools_local/wasm/sdcard/canned/hn-front.json"
    if not path.is_file():
        return []
    hits = json.loads(path.read_text(encoding="utf-8")).get("hits", [])
    return [h["title"] for h in hits if h.get("title")]


def table_titles(path, opener, pattern):
    """Titles out of a constexpr table, so a test need not read them off the panel.

    Two corpora used to take their expected string from the run the header had
    just drawn -- which is the fitted string, so `drawn == expected` held no
    matter how badly the title had been cut. A cold review proved it by
    truncating every title to five characters and watching both stay green.
    Read from the table, they cannot be circular.
    """
    src = (REPO / path).read_text(encoding="utf-8", errors="replace")
    block = src[src.index(opener):]
    block = block[: block.index("\n};")]
    return re.findall(pattern, block)



def bindings():
    """Which cut each font id really is, and which three each Faces set binds.

    BOTH ARE DERIVED, and that is not fussiness. A test that wrote down
    "kDisplayFontId is toybox_30" would keep passing after somebody rebound it,
    measuring one face while the app drew another -- and the whole value of
    this suite is that it measures the real cut. ToyboxFonts.cpp's
    insertFont() calls and ToyboxTheme.h's Faces functions are the two places
    those facts exist, so they are the two places these are read from.
    """
    fonts_h = (REPO / "src/apps_local/ui/ToyboxFonts.h").read_text()
    fonts_src = (REPO / "src/apps_local/ui/ToyboxFonts.cpp").read_text()
    theme_src = (REPO / "src/apps_local/ui/ToyboxTheme.h").read_text()

    data_of = dict(re.findall(r"^EpdFont\s+(\w+)\(&(\w+)\);", fonts_src, re.M))
    # EpdFontFamily(pointSize, &regular, ...) since CrossPoint 2.0; the point
    # size is optional here so either shape is read.
    font_of = dict(re.findall(r"^EpdFontFamily\s+(\w+)\((?:\d+,\s*)?&(\w+)\);", fonts_src, re.M))
    ids = []
    for font_id, family in re.findall(r"insertFont\((k\w+),\s*(\w+)\)", fonts_src):
        ids.append((font_id, data_of[font_of[family]]))

    struct = re.search(r"struct Faces \{([^}]*)\}", theme_src).group(1)
    default = re.findall(r"(\w+)\s*=\s*(k\w+);", struct)
    default = [v for _, v in default]
    faces = []
    for name, args in re.findall(r"inline Faces (\w+)\(\)\s*\{\s*return Faces\{([^}]*)\};", theme_src):
        slots = [a.strip() for a in args.split(",") if a.strip()] or default
        if len(slots) != 3:
            sys.exit("Faces %s does not name three slots: %r" % (name, args))
        faces.append((name, slots))
    # The id VALUES too: ToyboxFonts.h declares them beside a GfxRenderer
    # include, so a freestanding suite cannot include it to learn them.
    values = re.findall(r"constexpr int (k\w+FontId) = (0x[0-9A-Fa-f']+);", fonts_h)
    values = [(name, value.replace("'", "")) for name, value in values]
    return ids, faces, values


def main():
    out = pathlib.Path(sys.argv[1])
    link = link_titles()
    headlines = hn_headlines()
    guide = table_titles(
        "src/apps_local/dungeon/DungeonScreens.cpp",
        "constexpr GuidePage kGuide[] = {",
        r'\{\s*"([^"]+)",\s*\n?\s*"',
    )[::2]
    walk = table_titles(
        "src/apps_local/toybattle/ToyBattleHowTo.cpp",
        "kWalkPages[] = {",
        r'\{"([^"]+)",\s*(?:true|false),',
    )
    ids, faces, values = bindings()

    lines = [
        "// Generated by host-tests/fittedtitle/corpus.py. Do not edit; do not commit.",
        "#pragma once",
        "",
        "// Its own font includes, because it cannot rely on being included after",
        "// them: clang-format sorts an include block alphabetically, so a source",
        "// file's comment promising an order is a comment the formatter deletes the",
        "// meaning of. (It did, and the build said 'undeclared identifier",
        "// instrument_24' with nothing pointing at the formatter.)",
    ]
    for face in sorted({data for _id, data in ids}):
        lines.append('#include "fonts/%s.h"' % face)
    lines += [
        "",
        "namespace fitted {",
        "",
        "inline constexpr const char* kLinkGameTitles[] = {",
    ]
    lines += ["    %s," % c_string(t) for t in link]
    lines += [
        "};",
        "inline constexpr int kLinkGameTitleCount = %d;" % len(link),
        "",
        "inline constexpr const char* kHnHeadlines[] = {",
    ]
    lines += ["    %s," % c_string(t) for t in headlines]
    lines += [
        '    "",  // never empty, so the array is well formed with no capture',
        "};",
        "inline constexpr int kHnHeadlineCount = %d;" % len(headlines),
        "",
        "inline constexpr const char* kDungeonGuideTitles[] = {",
    ]
    lines += ["    %s," % c_string(t) for t in guide]
    lines += [
        "};",
        "inline constexpr int kDungeonGuideTitleCount = %d;" % len(guide),
        "",
        "inline constexpr const char* kToyBattleHowToTitles[] = {",
    ]
    lines += ["    %s," % c_string(t) for t in walk]
    lines += [
        "};",
        "inline constexpr int kToyBattleHowToTitleCount = %d;" % len(walk),
        "",
        "// The font ids themselves. ToyboxFonts.h declares them next to a",
        "// GfxRenderer include, so a freestanding suite reads them from here.",
    ]
    for name, value in values:
        lines.append("inline constexpr int %s = %s;" % (name, value))
    lines += [
        "",
        "// The cut behind each font id, from ToyboxFonts.cpp's insertFont calls.",
        "inline const EpdFontData* dataForId(const int id) {",
    ]
    for font_id, data in ids:
        lines.append("  if (id == %s) return &%s;" % (font_id, data))
    lines += [
        "  return nullptr;",
        "}",
        "",
        "// The three slots each Faces set binds, from ToyboxTheme.h.",
        "struct FaceSet {",
        "  const char* name;",
        "  int small;",
        "  int body;",
        "  int title;",
        "};",
        "inline constexpr FaceSet kFaceSets[] = {",
    ]
    for name, slots in faces:
        lines.append(
            '    {"%s", %s, %s, %s},' % (name, slots[0], slots[1], slots[2])
        )
    lines += [
        "};",
        "inline constexpr int kFaceSetCount = %d;" % len(faces),
        "",
        "}  // namespace fitted",
        "",
    ]
    out.write_text("\n".join(lines), encoding="utf-8")
    print(
        "corpus: %d link game titles, %d HN headlines, %d dungeon guide pages, %d how-to pages;"
        " %d font ids, %d face sets"
        % (len(link), len(headlines), len(guide), len(walk), len(ids), len(faces)),
        file=sys.stderr,
    )


if __name__ == "__main__":
    main()

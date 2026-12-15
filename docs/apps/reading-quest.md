# Reading Quest

A role-playing campaign you advance by reading. It is a port of CrossNext's
Reading Quest ([manuelx900/CrossNext](https://github.com/manuelx900/CrossNext),
branch `xteink`, MIT). This page covers what CrossRetro changed, the SD card it
needs, and the two file formats CrossRetro adds.

## What it is

- **On the shelf** as READING QUEST, the last row of the Apps folder, after
  READING STATS (appended, so no row moves).
- **The game is CrossNext's.** Campaign, hunts, requests, bestiary, shop,
  balance and save format are theirs, unchanged, under `src/apps_local/quest/`.
  Their host tests came along too (`host-tests/quest/`), so the rules are held
  to what CrossNext shipped.
- **Screens use the toybox header**: a back chevron on the left, the title, and
  a settings icon on the right where the screen allows it. Back on the top screen leaves through
  `shelf::leave()`.
- **Saves** go to `/.crosspoint/reading-adventure-v2/reading-quest-v10.dat`,
  CrossNext's own path and format, written through a temp file.

## Where the reading minutes come from

From the same place READING STATS reads them: `/.crosspoint/reading-sessions.dat`,
which the reader writes at the end of every session
([readingstats.md](readingstats.md)). The Quest reads it through
`readingstats::SessionCursor` (`src/apps_local/readingstats/ReadingStatsLog.h`)
and `questreading::Repository` (`QuestReading.cpp`) turns each session into the
record CrossNext's campaign expects (`QuestReadingCore.cpp`). A session that
crosses midnight counts on both days. The Quest does not hook into the reader
itself.

What this source cannot give the Quest:

- **Pages are always 0.** CrossRetro logs seconds, not pages. No Quest rule needs
  pages: goals are counted in minutes.
- **A book counts as finished** when the session that reached its end is logged
  (the session's `finished` flag).

No sessions file yet means no reading yet, not an error: the Quest opens at
zero minutes.

## The SD card

Everything big lives on the card, so the code is the only flash cost. All the
files go in one folder:

```
/apps/reading-adventure-v2/
  graphics.bin  story.bin  rewards.bin       CrossNext's packs, built by
  guardians.bin  bestiary-outfits.bin        CrossNext's own builders and
  celebrations.bin  *.json manifests         copied unchanged (about 28 MB).
  crossretro-art.bin                           CBQART01, below (about 220 KB).
  text-<bcp47>.bin                           CBQTXT01, below, one per language
                                             (about 115 KB for English).
```

If any of these is missing or does not match the firmware, the Quest shows its
"resources needed" notice and the folder path instead of the game, and Back
leaves. The text pack for the device language is used when it exists, and
`text-en.bin` otherwise.

### Downloading it

The notice has a DOWNLOAD button: it joins Wi-Fi and fetches the folder from
this repository's `art-2` release as one zip (about 8 MB), checks it against
the release's `art.txt`, unpacks it into the folder with every file checked
against the zip's own CRC, and deletes it (`src/apps_local/art/`). Maintainers make that release from a built
card with `tools_local/art/make_release.py`.

### Building it

The art sources are about 1.2 GB of PNGs in CrossNext's repository, so they are
not copied here. Build the folder from a CrossNext checkout:

```
git clone -b xteink https://github.com/manuelx900/CrossNext ../CrossNext
pip install pillow numpy          # CrossNext's builders need these
python tools_local/quest/pack_sd.py --crossnext ../CrossNext --out E:/
```

`--out` is the card root (or any folder you copy to it). Flags:

- `--skip-crossnext-packs` writes only `crossretro-art.bin` and `text-*.bin`.
  This takes seconds; the CrossNext packs take minutes.
- `--write-headers` regenerates `src/apps_local/quest/QuestTextIds.h` and
  `QuestCardArtIndex.h`. Run it after any change that adds or drops a `STR_`
  name in the Quest's sources, then rebuild the firmware and the text packs
  together. `host-tests/quest/test_pack.py` fails when the header is stale.

### Why the strings are on the card

The Quest shows 2,834 strings, about 115 KB in English. CrossRetro's I18n tables
hold one 16-bit offset per string per language for 35 languages, and each
language is capped at 64 KB. In those tables the Quest would cost about
216 KB of offsets on top of the English text, and it would not fit the cap
at all. So the Quest's sources mark themselves with `.own-strings`, which
`scripts/gen_i18n.py` skips, and `QuestText.h` redefines `tr()` within the
Quest to look strings up in the loaded pack.

## crossretro-art.bin (CBQART01)

The bitmaps CrossNext compiles into flash: 12 saga covers (176x112, 2 bits
per pixel), 133 keepsakes and 15 action icons (1 bit per pixel). Little-endian:

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 8 | magic `CBQART01` |
| 8 | 4 | u32 entry count (must equal `questcard::kEntries`, 160) |
| 12 | 16 x count | entries |
| ... | | picture data |

Each entry:

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 2 | u16 width |
| 2 | 2 | u16 height |
| 4 | 2 | i16 optical Y offset |
| 6 | 1 | u8 bits per pixel (1 or 2) |
| 7 | 1 | reserved, 0 |
| 8 | 4 | u32 data offset from the start of the file |
| 12 | 4 | u32 data size |

Covers come first, then keepsakes, then actions, at the indices in the
generated `QuestCardArtIndex.h`. A 1-bit row pads to a whole byte, so the size
is `ceil(w / 8) * h`. A 2-bit picture is `w * h / 4` bytes. The firmware
refuses the file if the count, a depth, a size or an offset is wrong.

## text-\<bcp47\>.bin (CBQTXT01)

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 8 | magic `CBQTXT01` |
| 8 | 4 | u32 string count (must equal `questtext::kCount`) |
| 12 | 4 | u32 ids hash (must equal `questtext::kIdsHash`) |
| 16 | 4 x count | u32 offsets into the blob |
| ... | | blob of NUL-terminated UTF-8 strings |

String `i` is the `i`th name in `QuestTextIds.h`, which lists every `STR_` name
the Quest's sources use, sorted. The ids hash is FNV-1a over those names joined
by NUL bytes, so a pack built for a different set of strings is refused
instead of showing the wrong words. Identical strings share one copy. A
string a language lacks falls back to its English text. The file must end in
a NUL, and every offset must land inside the blob.

## Loading

The Quest streams both CrossRetro files from the card so it needs no PSRAM.
On open, the art pack's header and fixed entry table (2.5 KB) and the text
pack's header and offset table (about 11 KB) are read into RAM. Covers, icons
and individual strings are read on demand into small reused buffers (a 5 KB
cover buffer, a largest-icon buffer, and eight 1.5 KB string slots), and the
files are closed when the Quest closes. Both files remain capped at 1 MB.
CrossNext's packs are read on demand through their own caches, as in
CrossNext.

## Differences from CrossNext

- Name entry uses CrossRetro's keyboard (`KeyboardEntryActivity`), not
  CrossNext's built-in one.
- Screens redraw with a fast full refresh, not a windowed one.
- CrossNext's limit on which buttons a screen offers
  (`limitButtonActions`) does nothing here. Every screen still works by
  touch and by the side keys.
- The Pet app's port also carries a copy of `PixelMenu` and `SdBitmapPack`
  (about 13 KB). Sharing one copy between the two would save that later.

## Flash cost

Measured with `pio run -e x4pro`: 7,654,258 bytes before, 7,846,886 after,
so the Quest costs 192,628 bytes. RAM went from 195,780 to 199,500 bytes.

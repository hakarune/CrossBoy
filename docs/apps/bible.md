# Bible

A reader for SWORD Bible modules, built for CrossRetro. SWORD is the open
module format of the CrossWire Bible Society's library, and the one Bible Study,
AndBible, Xiphos and others read, so the Bibles already downloaded in one of
those apps can be copied straight to the card. The app downloads nothing.

The app lives in `src/apps_local/bible/`:

- `BibleCanon.h` / `BibleCanon.cpp` hold the shape of the Bible: the 66 books,
  the verses in each chapter (KJV numbering), and where a verse sits in a
  module's index.
- `BibleModule.h` / `BibleModule.cpp` read a module's `.conf` and load one
  chapter from its files.
- `BibleText.h` / `BibleText.cpp` turn a verse's markup into plain text and lay
  a chapter out for reading.
- `BibleScreens.h` / `BibleScreens.cpp` are freestanding Toybox screen
  builders: the library, the book, chapter and verse grids, and the reader.
- `BibleActivity.h` / `BibleActivity.cpp` are the device layer: the card, the
  decompressor, taps and keys, and the saved place in `/.crosspoint/bible.txt`.

## Putting Bibles on the card

A SWORD library is two folders, `mods.d` (one small `.conf` file per module)
and `modules` (the text itself). Copy both into `/Bible/` on the card:

```
/Bible/mods.d/kjv.conf
/Bible/modules/texts/ztext/kjv/ot.bzs ...
```

`/sword/` works as well. The `DataPath` line of each `.conf` says where its
files are under that folder, so keep the layout as it is.

EPUB Bibles are books: they open in the reader like any other EPUB.

## Reading

- The first screen lists the Bibles found. Tap one to open it at your place.
- The reader shows the chapter a page at a time, a paragraph per verse with its
  number, and section titles where the module has them. `<` and `>` (or the Up
  and Down keys) turn pages, and go on to the next or previous chapter at the
  ends.
- GO TO opens the books: Old Testament or New, each book a tile. Then the
  chapters, then the verses. John 3:16 is JOHN, 3, 16.
- BIBLES goes back to the list. Picking another Bible opens it at the same
  book, chapter and verse.
- The app reopens at the Bible and verse you were reading.

## What it reads

| `.conf` key     | Read                                                        |
| --------------- | ----------------------------------------------------------- |
| `ModDrv`        | `RawText`, `RawText4`, `zText`, `zText4`                     |
| `CompressType`  | `ZIP` (zlib), or none                                       |
| `BlockType`     | `BOOK`, `CHAPTER`, `VERSE`                                  |
| `SourceType`    | `OSIS`, `ThML`, `GBF`, `TEI`, plain                         |
| `Encoding`      | `UTF-8`, or Latin-1 when it says nothing (SWORD's default)  |
| `Versification` | `KJV`, `KJVA`, or none                                      |

Markup is reduced to plain text. Footnotes, cross references, variant readings
and Strong's numbers are left out; section titles are kept on lines of their
own, and the divine name (LORD) is shown in capitals.

A compressed module holds a whole book (or chapter) per block. The block is
inflated as it is read and only as far as the last verse of the chapter wanted,
so Genesis 1 does not need all of Genesis in memory.

## Not yet

These are listed in the library with the reason they cannot open:

- Other verse numberings (Catholic, Orthodox, Luther and so on). The grids and
  the index follow the KJV's; other numberings need their own tables.
- Locked modules (a `CipherKey`), which need the key their seller gives.
- LZSS-compressed modules (rare and old).

Commentaries, dictionaries, maps and devotionals are not Bible texts and are
not listed at all.

## Tests

`host-tests/bible/run.sh` writes small modules of its own (made-up verse text)
in every layout the app reads, and reads every chapter of every book back. It
also checks the verse counts against the KJV totals, the index against SWORD's,
the `.conf` parsing, the markup and the encodings, a missing or damaged file,
and that a book-compressed module is inflated only up to the chapter wanted.
The UI suite checks every screen in both orientations, that every book, chapter
and verse is one tap, and the reader's controls.

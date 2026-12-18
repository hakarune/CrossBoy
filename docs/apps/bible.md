# Bible

A reader for SWORD Bible modules, built for CrossRetro. SWORD is the open
module format of the CrossWire Bible Society's library, and the one Bible Study,
AndBible, Xiphos and others read, so the Bibles already downloaded in one of
those apps can be copied straight to the card. The app downloads nothing.

The app lives in `src/apps_local/bible/`:

- `BibleCanon.h` / `BibleCanon.cpp` hold the shape of the Bible in each of
  SWORD's eighteen versifications: which books, in what order, the verses in
  each chapter, and where a verse sits in a module's index.
- `BibleCipher.h` is the cipher of locked modules.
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
  book, chapter and verse. If it does not have that place (Tobit in a KJV, or
  a chapter its numbering does not reach), it opens at the nearest one it has
  and says so above the text.
- A Bible with books beyond the 66 (the Apocrypha, or the deuterocanonical
  books) shows them on a third tab, MORE BOOKS. The books come in the Bible's
  own order, so a Synodal Bible has James straight after Acts.
- The app reopens at the Bible and verse you were reading.

## What it reads

| `.conf` key     | Read                                                        |
| --------------- | ----------------------------------------------------------- |
| `ModDrv`        | `RawText`, `RawText4`, `zText`, `zText4`                     |
| `CompressType`  | `ZIP` (zlib), `LZSS`, or none                               |
| `BlockType`     | `BOOK`, `CHAPTER`, `VERSE`                                  |
| `SourceType`    | `OSIS`, `ThML`, `GBF`, `TEI`, plain                         |
| `Encoding`      | `UTF-8`, or Latin-1 when it says nothing (SWORD's default)  |
| `Versification` | all eighteen of SWORD's, or none (the KJV's)                 |
| `CipherKey`     | a locked module once its key is written here                |

Markup is reduced to plain text. Footnotes, cross references, variant readings
and Strong's numbers are left out; section titles are kept on lines of their
own, and the divine name (LORD) is shown in capitals.

A compressed module holds a whole book (or chapter) per block. The block is
inflated as it is read and only as far as the last verse of the chapter wanted,
so Genesis 1 does not need all of Genesis in memory. Each verse is reduced to
plain words as soon as it is complete, so a chapter's markup is never held at
once either: Psalm 119 of a KJV with Strong's numbers is 113 KB of markup and
14 KB of words. Opening the longest chapter of each of twenty real Bibles
needs about 75 KB at its peak, 32 KB of it the decompressor's window, which
leaves room on the X4 as well as the X4 Pro.

Verses a translation joins into one paragraph (SWORD links them to the same
text) are shown once, under the first of them.

## Versifications

The eighteen: KJV, KJVA, NRSV, NRSVA, MT, Leningrad, Synodal, SynodalProt,
Vulg, German, Luther, Catholic, Catholic2, LXX, Orthodox, Segond, Calvin and
DarbyFr. Their verse counts come from PySword's tables (`canons.py`, MIT
licence), which are generated from SWORD's own; each table in use by a real
module was checked against the size of that module's index.

Switching Bibles keeps the book, chapter and verse numbers. Where two
numberings disagree about what a number means (most of the Psalms are one off
between the Vulgate and the KJV), the same numbers open, not the same words.

## Locked modules

A locked (paid) module's `.conf` has a `CipherKey=` line. Unlock it in a SWORD
app, or write the key the seller gave after the `=` yourself, and copy the
`.conf` again. Keys of the newer personalised kind (five groups joined by
dashes) are not supported.

## Not yet

These are listed in the library with the reason they cannot open:

- Locked modules whose key is not in their `.conf`, or is a personalised key.
- BZIP2- and XZ-compressed modules (rare).
- A versification SWORD does not have, if a module ever names one.

Commentaries, dictionaries, maps and devotionals are not Bible texts and are
not listed at all.

## Tests

`host-tests/bible/run.sh` writes small modules of its own (made-up verse text)
in every layout, compression and versification the app reads, locked and not,
and reads every chapter of every book back. It also checks the verse counts
against the KJV totals, each versification's index size against real modules,
the cipher, linked verses, the nearest place, the `.conf` parsing, the markup
and the encodings, a missing, cut-short or damaged file, the wrong key, and
that a book-compressed module is inflated only up to the chapter wanted.
The UI suite checks every screen in both orientations, that every book, chapter
and verse is one tap, and the reader's controls.

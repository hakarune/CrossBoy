#pragma once

// FORK CHANGE (CrossRetro): reading a SWORD Bible module. Freestanding: the
// files and the decompressor come in through BibleIo, so the same code runs on
// the device and in host-tests/bible.
//
// A SWORD module is a `.conf` file in `mods.d/` and a folder of data files
// named by the conf's DataPath. For a Bible text there are two kinds:
//
//   RawText, RawText4   `ot` and `nt` hold the text; `ot.vss` / `nt.vss` index
//                       it, one entry per verse: offset (4 bytes) and size (2,
//                       or 4 for RawText4), little-endian.
//   zText, zText4       the text is in compressed blocks (`ot.bzz`), indexed
//                       by `ot.bzs` (offset, compressed size, size: 4 bytes
//                       each), and `ot.bzv` says for each verse which block,
//                       where in it, and how long (4, 4 and 2 bytes, or 4 for
//                       zText4). The `b` is `c` or `v` for modules blocked by
//                       chapter or by verse. Blocks are zlib streams
//                       (CompressType=ZIP) or LZSS ones (CompressType=LZSS).
//
// A locked module's .conf has CipherKey=; once unlocked it holds the key, and
// each block (or, in a RawText module, each verse) is enciphered with it.
//
// A chapter is read by looking up its verses, then reading (or inflating) only
// as far into the file as the last of them, so even a module compressed a
// whole book at a time never needs the book in memory. Each verse is handed
// over as soon as it is complete and its markup dropped, so not even the
// chapter's markup is held at once: Psalm 119 of a KJV with Strong's numbers is
// 113 KB of markup and 14 KB of words.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "BibleCanon.h"

namespace bible {

enum class Driver : uint8_t { Unsupported, RawText, RawText4, ZText, ZText4 };
enum class Markup : uint8_t { Plain, Osis, Thml, Gbf, Tei };
enum class Encoding : uint8_t { Utf8, Latin1 };

// What a module's .conf says, as far as reading it goes.
struct Conf {
  std::string name;           // the [Section] name, such as KJV
  std::string description;    // Description=
  std::string dataPath;       // DataPath=, without a leading "./"
  std::string driverName;     // ModDrv= as written, for the message when unsupported
  std::string versification;  // Versification=; empty is the KJV's
  std::string compress;       // CompressType=: ZIP, LZSS, BZIP2, XZ or empty
  std::string language;       // Lang=
  Driver driver = Driver::Unsupported;
  Markup markup = Markup::Plain;
  Encoding encoding = Encoding::Latin1;
  char blockLetter = 'b';  // BlockType=BOOK, CHAPTER or VERSE
  bool hasCipher = false;  // CipherKey= present: a locked module
  std::string cipherKey;   // its key, empty until it is unlocked
};

// Reads a .conf file's text. Returns false if it has no [Section] name.
bool parseConf(const char* text, size_t length, Conf& out);

// Why a module cannot be opened, or nullptr if it can. Short, in capitals, for
// the list.
const char* unsupportedReason(const Conf& conf);

// The files and the decompressor, supplied by the device or the tests.
class BibleIo {
 public:
  virtual ~BibleIo() = default;
  // Reads up to `length` bytes at `offset` of `path`. Returns the number read,
  // or -1 if the file cannot be opened.
  virtual int readAt(const char* path, uint32_t offset, uint8_t* out, uint32_t length) = 0;
  // Inflates one zlib stream. Its bytes come from `fill`, a piece at a time
  // (a return of 0 is the end of them); the output goes to `sink` a piece at a
  // time, and inflating stops when `sink` returns false. Returns false if the
  // stream is corrupt.
  using Fill = size_t (*)(void* context, const uint8_t** data);
  using Sink = bool (*)(void* context, const uint8_t* data, size_t size);
  virtual bool inflate(Fill fill, void* fillContext, Sink sink, void* sinkContext) = 0;
};

// The versification a module is numbered by, or nullptr if it is one this
// reader does not know.
const Canon* canonOf(const Conf& conf);

enum class LoadError : uint8_t { None, Unsupported, NoChapter, Missing, Corrupt };

// Called for each entry of the chapter as soon as it is complete: 0 is the
// chapter's heading entry, 1..n the verses. Not in order: a chapter that spans
// two blocks comes as the blocks do. `raw` is the module's text, markup and
// all; the callee may take it. Entries the module leaves out are not called.
using EntryFn = void (*)(void* context, int entry, std::string& raw);

// Reads chapter `chapter` of `book` (a catalogue number) from the module whose
// data folder is `folder` (ending in '/').
LoadError loadChapter(BibleIo& io, const Conf& conf, const std::string& folder, int book, int chapter, EntryFn entry,
                      void* context);

}  // namespace bible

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
//                       chapter or by verse. Blocks are zlib streams.
//
// A chapter is read by looking up its verses, then reading (or inflating) only
// as far into the file as the last of them, so even a module compressed a
// whole book at a time never needs the book in memory.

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
  std::string name;         // the [Section] name, such as KJV
  std::string description;  // Description=
  std::string dataPath;     // DataPath=, without a leading "./"
  std::string driverName;   // ModDrv= as written, for the message when unsupported
  std::string versification = "KJV";
  std::string compress;  // CompressType=: ZIP, LZSS, BZIP2, XZ or empty
  std::string language;  // Lang=
  Driver driver = Driver::Unsupported;
  Markup markup = Markup::Plain;
  Encoding encoding = Encoding::Latin1;
  char blockLetter = 'b';  // BlockType=BOOK, CHAPTER or VERSE
  bool locked = false;     // CipherKey= present: a paid module needing its key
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
  // Inflates the zlib stream of `length` bytes at `offset` of `path`, handing
  // the output to `sink` a piece at a time; stops when `sink` returns false.
  // Returns false if the file cannot be read or the stream is corrupt.
  using Sink = bool (*)(void* context, const uint8_t* data, size_t size);
  virtual bool inflate(const char* path, uint32_t offset, uint32_t length, Sink sink, void* context) = 0;
};

// One chapter, as raw verse text straight from the module (markup and all).
struct RawChapter {
  // Index 0 is the chapter's heading entry, 1..n the verses.
  std::vector<std::string> entries;
};

enum class LoadError : uint8_t { None, Unsupported, NoChapter, Missing, Corrupt };

// Reads chapter `chapter` of `book` from the module whose data folder is
// `folder` (ending in '/'). Verses the module leaves out come back empty.
LoadError loadChapter(BibleIo& io, const Conf& conf, const std::string& folder, int book, int chapter, RawChapter& out);

}  // namespace bible

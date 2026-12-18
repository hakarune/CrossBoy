// FORK CHANGE (CrossRetro): reading a SWORD Bible module. See BibleModule.h.

#include "BibleModule.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>
#include <new>

#include "BibleCipher.h"

namespace bible {

namespace {

std::string trim(const std::string& s) {
  size_t a = 0;
  size_t b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}

std::string upper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

struct Entry {
  uint32_t block = 0;
  uint32_t start = 0;
  uint32_t size = 0;
};

// The verses of one block, in the order they sit in it, being copied out as
// the block is inflated.
struct Collect {
  const Entry* entries = nullptr;
  std::vector<int> order;  // entry numbers, by start
  size_t next = 0;         // the first entry not yet complete
  uint32_t at = 0;         // bytes of the block seen so far
  uint32_t end = 0;        // where the last wanted verse ends
  // The text of the entries begun and not yet complete: one or two at a time.
  std::vector<std::string> raw;
  EntryFn entryFn = nullptr;
  void* context = nullptr;
};

bool collectSink(void* context, const uint8_t* data, const size_t size) {
  auto* c = static_cast<Collect*>(context);
  const uint32_t from = c->at;
  const uint32_t to = c->at + static_cast<uint32_t>(size);
  for (size_t k = c->next; k < c->order.size(); ++k) {
    const int i = c->order[k];
    const Entry& e = c->entries[i];
    const uint32_t a = std::max(e.start, from);
    const uint32_t b = std::min(e.start + e.size, to);
    if (a < b) {
      std::string& raw = c->raw[i];
      if (raw.empty()) raw.reserve(e.size);  // once, not by doubling
      raw.append(reinterpret_cast<const char*>(data + (a - from)), b - a);
    }
    if (e.start >= to) break;
  }
  while (c->next < c->order.size()) {
    const int i = c->order[c->next];
    const Entry& e = c->entries[i];
    if (e.start + e.size > to) break;
    ++c->next;
    // Complete: hand it over and let its markup go.
    c->entryFn(c->context, i, c->raw[i]);
    std::string().swap(c->raw[i]);
  }
  c->at = to;
  // Stop inflating once the last verse wanted is complete.
  return c->at < c->end;
}

}  // namespace

bool parseConf(const char* text, const size_t length, Conf& out) {
  out = Conf{};
  std::string line;
  bool haveName = false;
  std::string sourceType;
  std::string encoding;
  std::string blockType;
  std::string key;
  std::string value;
  size_t i = 0;
  while (i <= length) {
    const char c = i < length ? text[i] : '\n';
    ++i;
    if (c != '\n') {
      line.push_back(c);
      continue;
    }
    // A line ending in a backslash continues on the next: long Description=
    // and About= values do this.
    if (!line.empty() && line.back() == '\\') {
      line.pop_back();
      continue;
    }
    const std::string t = trim(line);
    line.clear();
    if (t.empty() || t[0] == '#') continue;
    if (t[0] == '[') {
      const size_t close = t.find(']');
      if (close != std::string::npos && !haveName) {
        out.name = trim(t.substr(1, close - 1));
        haveName = !out.name.empty();
      }
      continue;
    }
    const size_t eq = t.find('=');
    if (eq == std::string::npos) continue;
    key = trim(t.substr(0, eq));
    value = trim(t.substr(eq + 1));
    if (key == "Description") {
      out.description = value;
    } else if (key == "DataPath") {
      std::string path = value;
      while (path.size() >= 2 && path[0] == '.' && path[1] == '/') path = path.substr(2);
      while (!path.empty() && path[0] == '/') path = path.substr(1);
      out.dataPath = path;
    } else if (key == "ModDrv") {
      out.driverName = value;
    } else if (key == "SourceType") {
      sourceType = upper(value);
    } else if (key == "Encoding") {
      encoding = upper(value);
    } else if (key == "Versification") {
      out.versification = value;
    } else if (key == "CompressType") {
      out.compress = upper(value);
    } else if (key == "BlockType") {
      blockType = upper(value);
    } else if (key == "Lang") {
      out.language = value;
    } else if (key == "CipherKey") {
      // Present means locked; empty means its key has not been entered.
      out.hasCipher = true;
      out.cipherKey = value;
    }
  }
  if (!haveName) return false;

  const std::string drv = upper(out.driverName);
  if (drv == "RAWTEXT") out.driver = Driver::RawText;
  if (drv == "RAWTEXT4") out.driver = Driver::RawText4;
  if (drv == "ZTEXT") out.driver = Driver::ZText;
  if (drv == "ZTEXT4") out.driver = Driver::ZText4;
  if (sourceType == "OSIS") out.markup = Markup::Osis;
  if (sourceType == "THML") out.markup = Markup::Thml;
  if (sourceType == "GBF") out.markup = Markup::Gbf;
  if (sourceType == "TEI") out.markup = Markup::Tei;
  // SWORD's default is Latin-1; modules written since say UTF-8.
  out.encoding = encoding == "UTF-8" || encoding == "UTF8" ? Encoding::Utf8 : Encoding::Latin1;
  if (blockType == "CHAPTER") out.blockLetter = 'c';
  if (blockType == "VERSE") out.blockLetter = 'v';
  if (out.description.empty()) out.description = out.name;
  return true;
}

const Canon* canonOf(const Conf& conf) { return findCanon(conf.versification.c_str()); }

const char* unsupportedReason(const Conf& conf) {
  if (conf.driver == Driver::Unsupported) return "NOT A BIBLE TEXT";
  if (conf.hasCipher && conf.cipherKey.empty()) return "LOCKED: PUT ITS KEY IN ITS .CONF";
  // A personalised key (five groups joined by dashes) is turned into the real
  // one by SWORD's own scheme, which this reader does not do.
  if (conf.hasCipher && std::count(conf.cipherKey.begin(), conf.cipherKey.end(), '-') == 4) {
    return "PERSONAL UNLOCK KEYS NOT SUPPORTED";
  }
  if (conf.hasCipher && conf.cipherKey.size() > 255) return "UNLOCK KEY TOO LONG";
  if (canonOf(conf) == nullptr) return "UNKNOWN VERSE NUMBERING";
  const bool compressed = conf.driver == Driver::ZText || conf.driver == Driver::ZText4;
  if (compressed && !conf.compress.empty() && conf.compress != "ZIP" && conf.compress != "LZSS") {
    return "COMPRESSION NOT SUPPORTED YET";
  }
  if (conf.dataPath.empty()) return "NO DATA PATH IN ITS .CONF";
  return nullptr;
}

namespace {

// The compressed bytes of one block, read a piece at a time and deciphered on
// the way if the module is locked.
struct Feed {
  BibleIo* io = nullptr;
  const char* path = nullptr;
  uint32_t offset = 0;
  uint32_t remaining = 0;
  Sapphire* cipher = nullptr;  // a fresh copy for this block, or nullptr
  bool failed = false;
  uint8_t buffer[1024];
};

size_t feedFill(void* context, const uint8_t** data) {
  auto* f = static_cast<Feed*>(context);
  if (f->remaining == 0 || f->failed) return 0;
  const uint32_t want = f->remaining < sizeof(f->buffer) ? f->remaining : static_cast<uint32_t>(sizeof(f->buffer));
  const int n = f->io->readAt(f->path, f->offset, f->buffer, want);
  if (n <= 0) {
    f->failed = true;
    return 0;
  }
  if (f->cipher != nullptr) {
    for (int i = 0; i < n; ++i) f->buffer[i] = f->cipher->decrypt(f->buffer[i]);
  }
  f->offset += static_cast<uint32_t>(n);
  f->remaining -= static_cast<uint32_t>(n);
  *data = f->buffer;
  return static_cast<size_t>(n);
}

// SWORD's LZSS (Haruhiko Okumura's): a 4,096-byte ring started with spaces up
// to 4,078; a flag byte says, low bit first, whether each of the next eight
// items is a literal byte (1) or a two-byte match (0) of 3 to 18 bytes from a
// 12-bit place in the ring.
bool lzssDecode(const BibleIo::Fill fill, void* fillContext, const BibleIo::Sink sink, void* sinkContext) {
  constexpr int kRing = 4096;
  constexpr int kMaxMatch = 18;
  constexpr int kThreshold = 3;
  // On the heap: the device's task stack is small.
  std::unique_ptr<uint8_t[]> ringBuffer(new (std::nothrow) uint8_t[kRing]);
  if (!ringBuffer) return false;
  uint8_t* ring = ringBuffer.get();
  for (int i = 0; i < kRing - kMaxMatch; ++i) ring[i] = ' ';
  for (int i = kRing - kMaxMatch; i < kRing; ++i) ring[i] = 0;
  int r = kRing - kMaxMatch;
  const uint8_t* in = nullptr;
  size_t avail = 0;
  // The next input byte, or -1 at the end.
  auto next = [&]() -> int {
    if (avail == 0) {
      avail = fill(fillContext, &in);
      if (avail == 0) return -1;
    }
    --avail;
    return *in++;
  };
  uint8_t out[256];
  size_t outLen = 0;
  auto put = [&](const uint8_t c) -> bool {
    out[outLen++] = c;
    if (outLen == sizeof(out)) {
      const size_t n = outLen;
      outLen = 0;
      return sink(sinkContext, out, n);
    }
    return true;
  };
  unsigned flags = 0;
  int flagsLeft = 0;
  for (;;) {
    if (flagsLeft == 0) {
      const int f = next();
      if (f < 0) break;
      flags = static_cast<unsigned>(f);
      flagsLeft = 8;
    }
    const bool literal = (flags & 1u) != 0;
    flags >>= 1;
    --flagsLeft;
    if (literal) {
      const int c = next();
      if (c < 0) break;
      ring[r] = static_cast<uint8_t>(c);
      r = (r + 1) & (kRing - 1);
      if (!put(static_cast<uint8_t>(c))) return true;
    } else {
      const int lo = next();
      const int hi = next();
      if (lo < 0 || hi < 0) break;
      const int pos = lo | ((hi & 0xF0) << 4);
      const int len = (hi & 0x0F) + kThreshold;
      for (int k = 0; k < len; ++k) {
        const uint8_t c = ring[(pos + k) & (kRing - 1)];
        ring[r] = c;
        r = (r + 1) & (kRing - 1);
        if (!put(c)) return true;
      }
    }
  }
  if (outLen > 0) sink(sinkContext, out, outLen);
  return true;
}

// Whether entry `i` of a RawText index slice points at the same text as an
// entry before it: a linked verse.
bool linkedEarlier(const uint8_t* index, const int i, const uint32_t width, const bool wide) {
  const uint8_t* p = index + static_cast<size_t>(i) * width;
  for (int j = 0; j < i; ++j) {
    const uint8_t* q = index + static_cast<size_t>(j) * width;
    if (std::memcmp(p, q, wide ? 8 : 6) == 0) return true;
  }
  return false;
}

}  // namespace

LoadError loadChapter(BibleIo& io, const Conf& conf, const std::string& folder, const int book, const int chapter,
                      const EntryFn entryFn, void* context) {
  if (unsupportedReason(conf) != nullptr) return LoadError::Unsupported;
  const Canon& canon = *canonOf(conf);
  const int verses = versesIn(canon, book, chapter);
  if (verses <= 0) return LoadError::NoChapter;
  const int count = verses + 1;  // the heading entry and the verses

  const char* testament = testamentOf(canon, book) == 0 ? "ot" : "nt";
  const uint32_t first = indexOf(canon, book, chapter, 0);
  const bool compressed = conf.driver == Driver::ZText || conf.driver == Driver::ZText4;
  const bool wide = conf.driver == Driver::RawText4 || conf.driver == Driver::ZText4;

  Sapphire master;
  if (conf.hasCipher) {
    master.initialize(reinterpret_cast<const uint8_t*>(conf.cipherKey.data()), conf.cipherKey.size());
  }

  std::vector<Entry> entries(static_cast<size_t>(count));
  std::vector<uint8_t> index;

  if (!compressed) {
    const uint32_t width = wide ? 8 : 6;
    index.resize(static_cast<size_t>(count) * width);
    const std::string vss = folder + testament + ".vss";
    const int got = io.readAt(vss.c_str(), first * width, index.data(), static_cast<uint32_t>(index.size()));
    if (got < 0) return LoadError::Missing;
    const std::string textPath = folder + testament;
    std::string text;
    for (int i = 0; i < count; ++i) {
      if (static_cast<uint32_t>(got) < (static_cast<uint32_t>(i) + 1) * width) break;  // past the end: empty
      const uint8_t* p = index.data() + static_cast<size_t>(i) * width;
      const uint32_t start = le32(p);
      const uint32_t size = wide ? le32(p + 4) : le16(p + 4);
      if (size == 0) continue;
      if (size > 64 * 1024) return LoadError::Corrupt;
      if (linkedEarlier(index.data(), i, width, wide)) continue;
      text.resize(size);
      const int n = io.readAt(textPath.c_str(), start, reinterpret_cast<uint8_t*>(&text[0]), size);
      if (n < 0) return LoadError::Missing;
      text.resize(static_cast<size_t>(n));
      if (conf.hasCipher) {
        Sapphire work = master;
        for (char& c : text) c = static_cast<char>(work.decrypt(static_cast<uint8_t>(c)));
      }
      entryFn(context, i, text);
    }
    return LoadError::None;
  }

  const uint32_t width = wide ? 12 : 10;
  index.resize(static_cast<size_t>(count) * width);
  const std::string base = folder + testament + "." + conf.blockLetter + "z";
  const std::string bzv = base + "v";
  const std::string bzs = base + "s";
  const std::string bzz = base + "z";
  const int got = io.readAt(bzv.c_str(), first * width, index.data(), static_cast<uint32_t>(index.size()));
  if (got < 0) return LoadError::Missing;
  std::vector<uint32_t> blocks;
  for (int i = 0; i < count; ++i) {
    Entry& e = entries[static_cast<size_t>(i)];
    if (static_cast<uint32_t>(got) < (static_cast<uint32_t>(i) + 1) * width) break;
    const uint8_t* p = index.data() + static_cast<size_t>(i) * width;
    e.block = le32(p);
    e.start = le32(p + 4);
    e.size = wide ? le32(p + 8) : le16(p + 8);
    if (e.size > 64 * 1024) return LoadError::Corrupt;
    if (e.size > 0 && std::find(blocks.begin(), blocks.end(), e.block) == blocks.end()) blocks.push_back(e.block);
  }
  index.clear();
  index.shrink_to_fit();

  const bool lzss = conf.compress == "LZSS";
  for (const uint32_t block : blocks) {
    uint8_t record[12];
    if (io.readAt(bzs.c_str(), block * 12u, record, 12) != 12) return LoadError::Missing;
    const uint32_t offset = le32(record);
    const uint32_t compressedSize = le32(record + 4);
    const uint32_t size = le32(record + 8);
    Collect c;
    c.entries = entries.data();
    c.raw.assign(static_cast<size_t>(count), std::string());
    c.entryFn = entryFn;
    c.context = context;
    for (int i = 0; i < count; ++i) {
      const Entry& e = entries[static_cast<size_t>(i)];
      if (e.size == 0 || e.block != block) continue;
      if (e.start + e.size > size) return LoadError::Corrupt;
      // A verse linked to one before it (the same text, as when a translation
      // renders several verses as one paragraph) is shown once, under the
      // first. Collecting each copy would hold, and print, Numbers 7:12-83 of
      // the Easy-to-Read Version 72 times.
      bool linked = false;
      for (int j = 0; j < i && !linked; ++j) {
        const Entry& p = entries[static_cast<size_t>(j)];
        linked = p.block == e.block && p.start == e.start && p.size == e.size;
      }
      if (linked) continue;
      c.order.push_back(i);
      c.end = std::max(c.end, e.start + e.size);
    }
    std::sort(c.order.begin(), c.order.end(),
              [&entries](const int a, const int b) { return entries[a].start < entries[b].start; });
    // On the heap, not the stack: the device's task stack is small.
    std::unique_ptr<Feed> feed(new (std::nothrow) Feed);
    if (!feed) return LoadError::Corrupt;
    feed->io = &io;
    feed->path = bzz.c_str();
    feed->offset = offset;
    feed->remaining = compressedSize;
    Sapphire work = master;
    feed->cipher = conf.hasCipher ? &work : nullptr;
    const bool ok = lzss ? lzssDecode(&feedFill, feed.get(), &collectSink, &c)
                         : io.inflate(&feedFill, feed.get(), &collectSink, &c);
    if (feed->failed) return LoadError::Missing;
    if (!ok || c.at < c.end) return LoadError::Corrupt;
  }
  return LoadError::None;
}

}  // namespace bible

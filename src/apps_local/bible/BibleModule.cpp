// FORK CHANGE (CrossRetro): reading a SWORD Bible module. See BibleModule.h.

#include "BibleModule.h"

#include <algorithm>
#include <cctype>
#include <cstring>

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
  RawChapter* out = nullptr;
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
    if (a < b) c->out->entries[i].append(reinterpret_cast<const char*>(data + (a - from)), b - a);
    if (e.start >= to) break;
  }
  while (c->next < c->order.size()) {
    const Entry& e = c->entries[c->order[c->next]];
    if (e.start + e.size > to) break;
    ++c->next;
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
      // An empty key is a locked module whose key has not been entered.
      out.locked = true;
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

const char* unsupportedReason(const Conf& conf) {
  if (conf.driver == Driver::Unsupported) return "NOT A BIBLE TEXT";
  if (conf.locked) return "LOCKED: NEEDS ITS UNLOCK KEY";
  if (upper(conf.versification) != "KJV" && upper(conf.versification) != "KJVA") {
    return "VERSE NUMBERING NOT SUPPORTED YET";
  }
  const bool compressed = conf.driver == Driver::ZText || conf.driver == Driver::ZText4;
  if (compressed && !conf.compress.empty() && conf.compress != "ZIP") return "COMPRESSION NOT SUPPORTED YET";
  if (conf.dataPath.empty()) return "NO DATA PATH IN ITS .CONF";
  return nullptr;
}

LoadError loadChapter(BibleIo& io, const Conf& conf, const std::string& folder, const int book, const int chapter,
                      RawChapter& out) {
  out.entries.clear();
  if (unsupportedReason(conf) != nullptr) return LoadError::Unsupported;
  const int verses = versesIn(book, chapter);
  if (verses <= 0) return LoadError::NoChapter;
  const int count = verses + 1;  // the heading entry and the verses
  out.entries.assign(static_cast<size_t>(count), std::string());

  const char* testament = testamentOf(book) == 0 ? "ot" : "nt";
  const uint32_t first = indexOf(book, chapter, 0);
  const bool compressed = conf.driver == Driver::ZText || conf.driver == Driver::ZText4;
  const bool wide = conf.driver == Driver::RawText4 || conf.driver == Driver::ZText4;

  std::vector<Entry> entries(static_cast<size_t>(count));
  std::vector<uint8_t> index;

  if (!compressed) {
    const uint32_t width = wide ? 8 : 6;
    index.resize(static_cast<size_t>(count) * width);
    const std::string vss = folder + testament + ".vss";
    const int got = io.readAt(vss.c_str(), first * width, index.data(), static_cast<uint32_t>(index.size()));
    if (got < 0) return LoadError::Missing;
    const std::string textPath = folder + testament;
    for (int i = 0; i < count; ++i) {
      if (static_cast<uint32_t>(got) < (static_cast<uint32_t>(i) + 1) * width) break;  // past the end: empty
      const uint8_t* p = index.data() + static_cast<size_t>(i) * width;
      const uint32_t start = le32(p);
      const uint32_t size = wide ? le32(p + 4) : le16(p + 4);
      if (size == 0) continue;
      if (size > 64 * 1024) return LoadError::Corrupt;
      std::string& text = out.entries[static_cast<size_t>(i)];
      text.resize(size);
      const int n = io.readAt(textPath.c_str(), start, reinterpret_cast<uint8_t*>(&text[0]), size);
      if (n < 0) return LoadError::Missing;
      text.resize(static_cast<size_t>(n));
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

  for (const uint32_t block : blocks) {
    uint8_t record[12];
    if (io.readAt(bzs.c_str(), block * 12u, record, 12) != 12) return LoadError::Missing;
    const uint32_t offset = le32(record);
    const uint32_t compressedSize = le32(record + 4);
    const uint32_t size = le32(record + 8);
    Collect c;
    c.entries = entries.data();
    c.out = &out;
    for (int i = 0; i < count; ++i) {
      const Entry& e = entries[static_cast<size_t>(i)];
      if (e.size == 0 || e.block != block) continue;
      if (e.start + e.size > size) return LoadError::Corrupt;
      c.order.push_back(i);
      c.end = std::max(c.end, e.start + e.size);
    }
    std::sort(c.order.begin(), c.order.end(),
              [&entries](const int a, const int b) { return entries[a].start < entries[b].start; });
    if (!io.inflate(bzz.c_str(), offset, compressedSize, &collectSink, &c)) return LoadError::Corrupt;
    if (c.at < c.end) return LoadError::Corrupt;
  }
  return LoadError::None;
}

}  // namespace bible

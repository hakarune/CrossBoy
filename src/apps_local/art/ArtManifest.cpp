#include "ArtManifest.h"

#include <cstdio>
#include <cstring>

namespace artpack {
namespace {

struct Folder {
  const char* pack;
  const char* folder;
};
constexpr Folder kFolders[] = {
    {"quest", "/apps/reading-adventure-v2/"},
    {"pet", "/apps/pet-v2/"},
};

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

// Copies the next space-separated word of [*at, end) into out. False when
// there is none or it does not fit.
bool word(const char*& at, const char* end, char* out, size_t outSize) {
  while (at < end && isSpace(*at)) ++at;
  const char* start = at;
  while (at < end && !isSpace(*at)) ++at;
  const size_t length = size_t(at - start);
  if (length == 0 || length >= outSize) return false;
  std::memcpy(out, start, length);
  out[length] = '\0';
  return true;
}

bool decimal(const char* text, uint32_t& out) {
  uint64_t value = 0;
  if (*text == '\0') return false;
  for (; *text; ++text) {
    if (*text < '0' || *text > '9') return false;
    value = value * 10 + uint64_t(*text - '0');
    if (value > 0xFFFFFFFFull) return false;
  }
  out = uint32_t(value);
  return true;
}

bool hex8(const char* text, uint32_t& out) {
  if (std::strlen(text) != 8) return false;
  uint32_t value = 0;
  for (; *text; ++text) {
    const char c = *text;
    uint32_t digit;
    if (c >= '0' && c <= '9') {
      digit = uint32_t(c - '0');
    } else if (c >= 'a' && c <= 'f') {
      digit = uint32_t(c - 'a' + 10);
    } else if (c >= 'A' && c <= 'F') {
      digit = uint32_t(c - 'A' + 10);
    } else {
      return false;
    }
    value = (value << 4) | digit;
  }
  out = value;
  return true;
}

void fail(char* error, size_t errorSize, int line, const char* what) {
  if (error && errorSize) std::snprintf(error, errorSize, "art list line %d: %s", line, what);
}

}  // namespace

const char* folderFor(const char* pack) {
  if (!pack) return nullptr;
  for (const auto& entry : kFolders)
    if (std::strcmp(entry.pack, pack) == 0) return entry.folder;
  return nullptr;
}

bool safeName(const char* name) {
  if (!name || !*name || *name == '.') return false;
  size_t length = 0;
  for (const char* c = name; *c; ++c, ++length) {
    const bool ok = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '.' ||
                    *c == '_' || *c == '-';
    if (!ok) return false;
  }
  return length < kMaxName;
}

bool parse(const char* text, const size_t length, Manifest& out, char* error, const size_t errorSize) {
  out.count = 0;
  if (error && errorSize) error[0] = '\0';
  if (!text || length > kMaxListBytes) {
    fail(error, errorSize, 0, "too large");
    return false;
  }
  const char* at = text;
  const char* const end = text + length;
  int line = 0;
  while (at < end) {
    ++line;
    const char* lineEnd = static_cast<const char*>(std::memchr(at, '\n', size_t(end - at)));
    if (!lineEnd) lineEnd = end;
    const char* cursor = at;
    while (cursor < lineEnd && isSpace(*cursor)) ++cursor;
    if (cursor < lineEnd && *cursor != '#') {
      if (out.count >= kMaxFiles) {
        fail(error, errorSize, line, "too many files");
        return false;
      }
      File& file = out.files[out.count];
      char bytes[16]{}, crc[16]{};
      const bool fields = word(cursor, lineEnd, file.pack, sizeof(file.pack)) &&
                          word(cursor, lineEnd, file.name, sizeof(file.name)) &&
                          word(cursor, lineEnd, bytes, sizeof(bytes)) && word(cursor, lineEnd, crc, sizeof(crc));
      while (cursor < lineEnd && isSpace(*cursor)) ++cursor;
      if (!fields || cursor != lineEnd) {
        fail(error, errorSize, line, "expected <pack> <name> <bytes> <crc32>");
        return false;
      }
      if (!folderFor(file.pack)) {
        fail(error, errorSize, line, "unknown pack");
        return false;
      }
      if (!safeName(file.name)) {
        fail(error, errorSize, line, "unsafe file name");
        return false;
      }
      if (!decimal(bytes, file.bytes) || file.bytes == 0) {
        fail(error, errorSize, line, "bad size");
        return false;
      }
      if (!hex8(crc, file.crc32)) {
        fail(error, errorSize, line, "bad crc32");
        return false;
      }
      for (int i = 0; i < out.count; ++i) {
        if (std::strcmp(out.files[i].pack, file.pack) == 0 && std::strcmp(out.files[i].name, file.name) == 0) {
          fail(error, errorSize, line, "file listed twice");
          return false;
        }
      }
      ++out.count;
    }
    at = lineEnd < end ? lineEnd + 1 : end;
  }
  return true;
}

int fileCount(const Manifest& manifest, const char* pack) {
  int count = 0;
  for (int i = 0; i < manifest.count; ++i)
    if (std::strcmp(manifest.files[i].pack, pack) == 0) ++count;
  return count;
}

uint64_t totalBytes(const Manifest& manifest, const char* pack) {
  uint64_t total = 0;
  for (int i = 0; i < manifest.count; ++i)
    if (std::strcmp(manifest.files[i].pack, pack) == 0) total += manifest.files[i].bytes;
  return total;
}

bool isArchive(const File& file) {
  const size_t n = std::strlen(file.name);
  return n > 4 && std::strcmp(file.name + n - 4, ".zip") == 0;
}

bool assetName(const File& file, char* out, const size_t outSize) {
  const int written = std::snprintf(out, outSize, "%s-%s", file.pack, file.name);
  return written > 0 && size_t(written) < outSize;
}

uint32_t crc32(uint32_t crc, const uint8_t* data, size_t length) {
  static uint32_t table[256];
  static bool built = false;
  if (!built) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    built = true;
  }
  crc = ~crc;
  while (length--) crc = table[(crc ^ *data++) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void formatBytes(const uint64_t bytes, char* out, const size_t outSize) {
  if (bytes >= 1024ull * 1024ull) {
    const uint64_t tenths = (bytes * 10 + 512 * 1024) / (1024 * 1024);
    std::snprintf(out, outSize, "%u.%u MB", unsigned(tenths / 10), unsigned(tenths % 10));
  } else {
    std::snprintf(out, outSize, "%u KB", unsigned((bytes + 1023) / 1024));
  }
}

}  // namespace artpack

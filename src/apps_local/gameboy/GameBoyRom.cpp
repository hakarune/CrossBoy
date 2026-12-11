#include "GameBoyRom.h"

namespace gameboy {

namespace {

size_t length(const char* s) {
  size_t n = 0;
  while (s[n] != '\0') ++n;
  return n;
}

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool endsWithIgnoringCase(const char* name, const char* ext) {
  const size_t n = length(name);
  const size_t e = length(ext);
  if (n <= e) return false;  // ".gb" alone is not a game
  for (size_t i = 0; i < e; ++i) {
    if (lower(name[n - e + i]) != lower(ext[i])) return false;
  }
  return true;
}

// Append `suffix` to `base` under a hard bound. Returns false and empties
// `out` when it would not fit, rather than truncating: a truncated path names a
// different file, and for the save paths that is somebody else's save.
bool appendSuffix(const char* base, const char* suffix, char* out, const size_t outSize) {
  const size_t b = base == nullptr ? 0 : length(base);
  const size_t s = length(suffix);
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';
  if (base == nullptr || b == 0) return false;
  if (b + s + 1 > outSize || b + s + 1 > kMaxPathLength) return false;
  for (size_t i = 0; i < b; ++i) out[i] = base[i];
  for (size_t i = 0; i < s; ++i) out[b + i] = suffix[i];
  out[b + s] = '\0';
  return true;
}

}  // namespace

bool saveFilePathFor(const char* romPath, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';
  if (romPath == nullptr) return false;
  const size_t n = length(romPath);
  if (n == 0) return false;

  // The last '/' and the last '.', and the dot only counts when it comes after
  // the slash. `/Games/v1.0/MARIO` has a dot in its DIRECTORY and no extension
  // on the file; replacing from that dot would write `/Games/v1.sav`.
  size_t slash = n;  // n = "no slash"
  size_t dot = n;
  for (size_t i = 0; i < n; ++i) {
    if (romPath[i] == '/') slash = i;
    if (romPath[i] == '.') dot = i;
  }
  const bool hasExtension = dot != n && (slash == n || dot > slash);
  // A dot immediately after the slash is a dotfile, not an extension, so it
  // keeps its name and gains .sav rather than becoming "/Games/.sav".
  const bool dotfile = hasExtension && slash != n && dot == slash + 1;

  const size_t stem = (hasExtension && !dotfile) ? dot : n;
  if (stem == 0) return false;
  constexpr char kExt[] = ".sav";
  const size_t e = sizeof(kExt) - 1;
  if (stem + e + 1 > outSize || stem + e + 1 > kMaxPathLength) return false;
  for (size_t i = 0; i < stem; ++i) out[i] = romPath[i];
  for (size_t i = 0; i < e; ++i) out[stem + i] = kExt[i];
  out[stem + e] = '\0';
  return true;
}

bool tempSavePathFor(const char* savePath, char* out, const size_t outSize) {
  return appendSuffix(savePath, ".tmp", out, outSize);
}

bool backupSavePathFor(const char* savePath, char* out, const size_t outSize) {
  return appendSuffix(savePath, ".bak", out, outSize);
}

bool autoSavePathFor(const char* savePath, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';
  if (savePath == nullptr) return false;
  // saveFilePathFor always ends in ".sav"; the slot keeps that extension so the
  // file is still recognisably a save, and gains ".auto" before it.
  constexpr char kSav[] = ".sav";
  const size_t n = length(savePath);
  const size_t e = sizeof(kSav) - 1;
  bool endsInSav = n > e;
  for (size_t i = 0; endsInSav && i < e; ++i) endsInSav = savePath[n - e + i] == kSav[i];
  if (!endsInSav) return appendSuffix(savePath, ".auto", out, outSize);
  constexpr char kAuto[] = ".auto.sav";
  const size_t stem = n - e;
  const size_t a = sizeof(kAuto) - 1;
  if (stem + a + 1 > outSize || stem + a + 1 > kMaxPathLength) return false;
  for (size_t i = 0; i < stem; ++i) out[i] = savePath[i];
  for (size_t i = 0; i < a; ++i) out[stem + i] = kAuto[i];
  out[stem + a] = '\0';
  return true;
}

bool slotRecordPathFor(const char* savePath, char* out, const size_t outSize) {
  return appendSuffix(savePath, ".slots", out, outSize);
}

bool isRomFilename(const char* name) {
  if (name == nullptr) return false;
  return endsWithIgnoringCase(name, ".gb") || endsWithIgnoringCase(name, ".gbc");
}

bool isColourRomFilename(const char* name) {
  if (name == nullptr) return false;
  return endsWithIgnoringCase(name, ".gbc");
}

bool romTitleFromHeader(const uint8_t* header, const size_t headerSize, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';
  if (header == nullptr || headerSize < kRomHeaderSize || outSize < 2) return false;

  // The title field is 0x134..0x143. On a CGB cartridge the last bytes of it
  // are the manufacturer code and the CGB flag, so reading all sixteen can
  // append binary to the name; the trailing NULs and spaces are trimmed either
  // way, and any non-printable byte ENDS the title rather than being drawn.
  constexpr size_t kTitleAt = 0x134;
  constexpr size_t kTitleMax = 16;
  size_t count = 0;
  const size_t room = outSize - 1 < kTitleMax ? outSize - 1 : kTitleMax;
  for (size_t i = 0; i < room; ++i) {
    const uint8_t c = header[kTitleAt + i];
    if (c < 0x20 || c > 0x7E) break;  // NUL padding, or the CGB flag's high byte
    out[count++] = static_cast<char>(c);
  }
  while (count > 0 && out[count - 1] == ' ') --count;
  out[count] = '\0';
  return count > 0;
}

}  // namespace gameboy

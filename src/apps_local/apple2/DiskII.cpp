#include "DiskII.h"

#include <cstring>

namespace apple2 {

// Every byte a 6-and-2 disk can hold: high bit set, no two zero bits in a row,
// at least one pair of ones, and never the D5/AA marks. Sixty-four of them,
// indexed by the six-bit value they carry.
const uint8_t DiskII::kWrite62[64] = {
    0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3,
    0xB4, 0xB5, 0xB6, 0xB7, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xCB, 0xCD, 0xCE, 0xCF, 0xD3,
    0xD6, 0xD7, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE5, 0xE6, 0xE7, 0xE9, 0xEA, 0xEB, 0xEC,
    0xED, 0xEE, 0xEF, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
};

// The 5-and-3 encoding of DOS 3.2 and earlier: every byte with the high bit
// set, no two zero bits in a row, and not the D5/AA marks. Thirty-two of them.
const uint8_t DiskII::kWrite53[32] = {
    0xAB, 0xAD, 0xAE, 0xAF, 0xB5, 0xB6, 0xB7, 0xBA, 0xBB, 0xBD, 0xBE, 0xBF, 0xD6, 0xD7, 0xDA, 0xDB,
    0xDD, 0xDE, 0xDF, 0xEA, 0xEB, 0xED, 0xEE, 0xEF, 0xF5, 0xF6, 0xF7, 0xFA, 0xFB, 0xFD, 0xFE, 0xFF,
};

// Physical sector -> image sector. DOS 3.3 lays its logical sectors out with a
// software interleave; ProDOS uses a different one. The physical sector number
// is what the address field says, and the order picks the 256 bytes it holds.
const uint8_t DiskII::kDosOrder[16] = {0x0, 0x7, 0xE, 0x6, 0xD, 0x5, 0xC, 0x4, 0xB, 0x3, 0xA, 0x2, 0x9, 0x1, 0x8, 0xF};
const uint8_t DiskII::kProdosOrder[16] = {0x0, 0x8, 0x1, 0x9, 0x2, 0xA, 0x3, 0xB,
                                          0x4, 0xC, 0x5, 0xD, 0x6, 0xE, 0x7, 0xF};

namespace {

constexpr int kGap1 = 48;
constexpr int kGap2 = 6;
constexpr int kGap3 = 27;

// Where DOS 3.2 lays its 13 sectors around a track: sector n sits at the
// position whose index times 10 is n, mod 13 (0 10 7 4 1 11 8 5 2 12 9 6 3).
// The address field carries the sector number, so the order only has to
// look like a real disk's.
constexpr int kGap3Thirteen = 47;

uint8_t reverse2(const uint8_t v) { return static_cast<uint8_t>(((v & 1u) << 1) | ((v & 2u) >> 1)); }

const uint8_t* readTable() {
  // Disk byte -> six-bit value, 0xFF for a byte the encoding never writes.
  static uint8_t table[256];
  static bool built = false;
  if (!built) {
    std::memset(table, 0xFF, sizeof(table));
    for (int i = 0; i < 64; ++i) table[DiskII::kWrite62[i]] = static_cast<uint8_t>(i);
    built = true;
  }
  return table;
}

const uint8_t* readTable53() {
  static uint8_t table[256];
  static bool built = false;
  if (!built) {
    std::memset(table, 0xFF, sizeof(table));
    for (int i = 0; i < 32; ++i) table[DiskII::kWrite53[i]] = static_cast<uint8_t>(i);
    built = true;
  }
  return table;
}

// The 410 five-bit values of a 5-and-3 field, in the order they are written:
// 154 "three" values (from the last down), then 256 "five" values. The
// bytes go in chunks of five, the last chunk first: the top five bits of
// each are a "five" value, and the low three bits of the five bytes make up
// three "three" values. Byte 255 stands alone.
uint8_t g53[410];

}  // namespace

void DiskII::encode53(const uint8_t* data, uint8_t* out) {
  uint8_t* three = g53;  // three[i] is written at 153 - i
  uint8_t* five = g53 + 154;
  static uint8_t t[154];
  for (int c = 0; c < 51; ++c) {
    const int i = 50 - c;
    const uint8_t* b = data + c * 5;
    five[i] = static_cast<uint8_t>(b[0] >> 3);
    five[51 + i] = static_cast<uint8_t>(b[1] >> 3);
    five[102 + i] = static_cast<uint8_t>(b[2] >> 3);
    five[153 + i] = static_cast<uint8_t>(b[3] >> 3);
    five[204 + i] = static_cast<uint8_t>(b[4] >> 3);
    t[i] = static_cast<uint8_t>(((b[0] & 7u) << 2) | (((b[3] >> 2) & 1u) << 1) | ((b[4] >> 2) & 1u));
    t[51 + i] = static_cast<uint8_t>(((b[1] & 7u) << 2) | (((b[3] >> 1) & 1u) << 1) | ((b[4] >> 1) & 1u));
    t[102 + i] = static_cast<uint8_t>(((b[2] & 7u) << 2) | ((b[3] & 1u) << 1) | (b[4] & 1u));
  }
  five[255] = static_cast<uint8_t>(data[255] >> 3);
  t[153] = static_cast<uint8_t>(data[255] & 7u);
  for (int k = 0; k < 154; ++k) three[k] = t[153 - k];
  uint8_t prev = 0;
  for (int k = 0; k < 410; ++k) {
    out[k] = kWrite53[(g53[k] ^ prev) & 0x1F];
    prev = g53[k];
  }
  out[410] = kWrite53[prev & 0x1F];
}

bool DiskII::decode53(const uint8_t* in, uint8_t* data) {
  const uint8_t* table = readTable53();
  uint8_t prev = 0;
  for (int k = 0; k < 410; ++k) {
    const uint8_t v = table[in[k]];
    if (v == 0xFF) return false;
    prev = static_cast<uint8_t>(prev ^ v);
    g53[k] = prev;
  }
  const uint8_t check = table[in[410]];
  if (check == 0xFF || check != prev) return false;
  const uint8_t* five = g53 + 154;
  const auto three = [](const int i) { return g53[153 - i]; };
  for (int c = 0; c < 51; ++c) {
    const int i = 50 - c;
    const uint8_t t1 = three(i);
    const uint8_t t2 = three(51 + i);
    const uint8_t t3 = three(102 + i);
    uint8_t* b = data + c * 5;
    b[0] = static_cast<uint8_t>((five[i] << 3) | (t1 >> 2));
    b[1] = static_cast<uint8_t>((five[51 + i] << 3) | (t2 >> 2));
    b[2] = static_cast<uint8_t>((five[102 + i] << 3) | (t3 >> 2));
    b[3] = static_cast<uint8_t>((five[153 + i] << 3) | ((t1 & 2u) << 1) | (t2 & 2u) | ((t3 & 2u) >> 1));
    b[4] = static_cast<uint8_t>((five[204 + i] << 3) | ((t1 & 1u) << 2) | ((t2 & 1u) << 1) | (t3 & 1u));
  }
  data[255] = static_cast<uint8_t>((five[255] << 3) | (three(153) & 7u));
  return true;
}

void DiskII::encode62(const uint8_t* data, uint8_t* out) {
  // 86 auxiliary six-bit values carry the low two bits of every byte, three to
  // a value and each pair bit-reversed; then the top six bits of the 256
  // bytes. Each is written XORed with the one before, and the last value
  // itself is the checksum. Static, not a local: AGENTS.md caps a frame's
  // locals at 256 bytes, and only the main task ever encodes or decodes.
  static uint8_t buf[342];
  for (int k = 0; k < 86; ++k) {
    uint8_t v = reverse2(data[k] & 3u);
    v = static_cast<uint8_t>(v | (reverse2(data[k + 86] & 3u) << 2));
    if (k + 172 < 256) v = static_cast<uint8_t>(v | (reverse2(data[k + 172] & 3u) << 4));
    buf[k] = v;
  }
  for (int i = 0; i < 256; ++i) buf[86 + i] = static_cast<uint8_t>(data[i] >> 2);
  uint8_t prev = 0;
  for (int k = 0; k < 342; ++k) {
    out[k] = kWrite62[(buf[k] ^ prev) & 0x3F];
    prev = buf[k];
  }
  out[342] = kWrite62[prev & 0x3F];
}

bool DiskII::decode62(const uint8_t* in, uint8_t* data) {
  const uint8_t* table = readTable();
  static uint8_t buf[342];
  uint8_t prev = 0;
  for (int k = 0; k < 342; ++k) {
    const uint8_t v = table[in[k]];
    if (v == 0xFF) return false;
    prev = static_cast<uint8_t>(prev ^ v);
    buf[k] = prev;
  }
  const uint8_t check = table[in[342]];
  if (check == 0xFF || check != prev) return false;
  for (int i = 0; i < 256; ++i) {
    const int k = i % 86;
    const int shift = (i / 86) * 2;
    const uint8_t low = reverse2(static_cast<uint8_t>((buf[k] >> shift) & 3u));
    data[i] = static_cast<uint8_t>((buf[86 + i] << 2) | low);
  }
  return true;
}

void DiskII::nibblizeTrack(const uint8_t* image, const int t) {
  uint8_t* p = nib + static_cast<size_t>(t) * kTrackBytes;
  std::memset(p, 0xFF, kTrackBytes);
  size_t at = kGap1;
  const uint8_t* order = format == DiskFormat::ProdosOrder ? kProdosOrder : kDosOrder;
  const auto put44 = [&](const uint8_t v) {
    p[at++] = static_cast<uint8_t>((v >> 1) | 0xAA);
    p[at++] = static_cast<uint8_t>(v | 0xAA);
  };
  for (int s = 0; s < kSectors; ++s) {
    p[at++] = 0xD5;
    p[at++] = 0xAA;
    p[at++] = 0x96;
    put44(kVolume);
    put44(static_cast<uint8_t>(t));
    put44(static_cast<uint8_t>(s));
    put44(static_cast<uint8_t>(kVolume ^ t ^ s));
    p[at++] = 0xDE;
    p[at++] = 0xAA;
    p[at++] = 0xEB;
    at += kGap2;
    p[at++] = 0xD5;
    p[at++] = 0xAA;
    p[at++] = 0xAD;
    const uint8_t* sector = image + (static_cast<size_t>(t) * kSectors + order[s]) * kSectorBytes;
    encode62(sector, p + at);
    at += 343;
    p[at++] = 0xDE;
    p[at++] = 0xAA;
    p[at++] = 0xEB;
    at += kGap3;
  }
}

void DiskII::nibblizeTrack13(const uint8_t* image, const int t) {
  uint8_t* p = nib + static_cast<size_t>(t) * kTrackBytes;
  std::memset(p, 0xFF, kTrackBytes);
  size_t at = kGap1;
  const auto put44 = [&](const uint8_t v) {
    p[at++] = static_cast<uint8_t>((v >> 1) | 0xAA);
    p[at++] = static_cast<uint8_t>(v | 0xAA);
  };
  for (int pos = 0; pos < kSectors13; ++pos) {
    const int s = (pos * 10) % kSectors13;
    p[at++] = 0xD5;
    p[at++] = 0xAA;
    p[at++] = 0xB5;
    put44(kVolume);
    put44(static_cast<uint8_t>(t));
    put44(static_cast<uint8_t>(s));
    put44(static_cast<uint8_t>(kVolume ^ t ^ s));
    p[at++] = 0xDE;
    p[at++] = 0xAA;
    p[at++] = 0xEB;
    at += kGap2;
    p[at++] = 0xD5;
    p[at++] = 0xAA;
    p[at++] = 0xAD;
    encode53(image + (static_cast<size_t>(t) * kSectors13 + s) * kSectorBytes, p + at);
    at += 411;
    p[at++] = 0xDE;
    p[at++] = 0xAA;
    p[at++] = 0xEB;
    at += kGap3Thirteen;
  }
}

bool DiskII::insert(const uint8_t* image, const size_t size, const DiskFormat fmt, const bool protect) {
  eject();
  if (nib == nullptr || image == nullptr) return false;
  if (fmt == DiskFormat::Nib) {
    if (size != kNibBytes) return false;
    std::memcpy(nib, image, kNibBytes);
    // A 13-sector disk says so in every address field; track 0 is enough.
    thirteen = false;
    for (size_t i = 0; i + 2 < kTrackBytes && !thirteen; ++i) {
      thirteen = nib[i] == 0xD5 && nib[i + 1] == 0xAA && nib[i + 2] == 0xB5;
    }
  } else if (fmt == DiskFormat::Thirteen) {
    if (size != kImage13Bytes) return false;
    for (int t = 0; t < kTracks; ++t) nibblizeTrack13(image, t);
    thirteen = true;
  } else if (fmt == DiskFormat::DosOrder || fmt == DiskFormat::ProdosOrder) {
    if (size != kImageBytes) return false;
    format = fmt;
    for (int t = 0; t < kTracks; ++t) nibblizeTrack(image, t);
    thirteen = false;
  } else {
    return false;
  }
  format = fmt;
  writeProtected = protect;
  position = 0;
  dirty = 0;
  return true;
}

void DiskII::eject() {
  format = DiskFormat::None;
  dirty = 0;
}

void DiskII::stepHead(const int phase, const bool on) {
  if (on) {
    phases = static_cast<uint8_t>(phases | (1u << phase));
  } else {
    phases = static_cast<uint8_t>(phases & ~(1u << phase));
    return;
  }
  // The head moves one half-track toward the magnet that just came on, when
  // that magnet is beside the one it sits over.
  const int current = halfTrack & 3;
  if (phase == ((current + 1) & 3)) {
    ++halfTrack;
  } else if (phase == ((current + 3) & 3)) {
    --halfTrack;
  }
  if (halfTrack < 0) halfTrack = 0;
  if (halfTrack > kTracks * 2 - 1) halfTrack = kTracks * 2 - 1;
}

uint8_t DiskII::access(const uint8_t reg, const bool isWrite, const uint8_t value) {
  switch (reg & 0x0F) {
    case 0x0:
    case 0x1:
    case 0x2:
    case 0x3:
    case 0x4:
    case 0x5:
    case 0x6:
    case 0x7:
      stepHead((reg >> 1) & 3, (reg & 1) != 0);
      break;
    case 0x8:
      motor = false;
      break;
    case 0x9:
      motor = true;
      break;
    case 0xA:
    case 0xB:
      // Drive 1 and drive 2 select. Only drive 1 exists; a swap goes through
      // the app's menu instead.
      break;
    case 0xC:
      q6 = false;
      break;
    case 0xD:
      q6 = true;
      break;
    case 0xE:
      q7 = false;
      break;
    case 0xF:
      q7 = true;
      break;
  }

  // Write mode with Q6 high: a write to the controller loads the data latch.
  if (isWrite && q6 && q7) latch = value;

  if ((reg & 0x0F) == 0xC) {
    if (format == DiskFormat::None || nib == nullptr) return 0;
    const int t = halfTrack / 2;
    uint8_t* p = nib + static_cast<size_t>(t) * kTrackBytes;
    if (q7) {
      // Shift the latch out onto the surface.
      if (motor && !writeProtected) {
        p[position] = latch;
        dirty |= (1ull << t);
      }
    } else {
      latch = p[position];
    }
    if (++position >= kTrackBytes) position = 0;
    return latch;
  }
  // Q6 high, Q7 low: reading Q7L senses the write-protect notch on bit 7.
  if ((reg & 0x0F) == 0xE && q6 && !isWrite) return writeProtected ? 0x80 : 0x00;
  return (reg & 1) ? 0 : latch;
}

bool DiskII::decodeTrack(const int t, uint8_t* out, uint16_t& found) const {
  found = 0;
  if (nib == nullptr || t < 0 || t >= kTracks) return false;
  if (format == DiskFormat::None || format == DiskFormat::Nib) return false;
  const bool five3 = format == DiskFormat::Thirteen;
  const uint8_t* p = nib + static_cast<size_t>(t) * kTrackBytes;
  const uint8_t* order = format == DiskFormat::ProdosOrder ? kProdosOrder : kDosOrder;
  const auto at = [p](const size_t i) { return p[i % kTrackBytes]; };
  const auto get44 = [&](const size_t i) { return static_cast<uint8_t>(((at(i) << 1) | 1u) & at(i + 1)); };
  static uint8_t field[411];
  const uint8_t mark = five3 ? 0xB5 : 0x96;
  const int sectors = sectorsPerTrack();
  const size_t fieldBytes = five3 ? 411 : 343;
  for (size_t i = 0; i < kTrackBytes; ++i) {
    if (at(i) != 0xD5 || at(i + 1) != 0xAA || at(i + 2) != mark) continue;
    const uint8_t vol = get44(i + 3);
    const uint8_t trk = get44(i + 5);
    const uint8_t sec = get44(i + 7);
    const uint8_t chk = get44(i + 9);
    if (static_cast<uint8_t>(vol ^ trk ^ sec) != chk || sec >= sectors || trk != t) continue;
    // The data field follows within a short gap. DOS rewrites it with its own
    // self-sync run in front, so the search allows for more than our own gap.
    for (size_t j = i + 14; j < i + 14 + 96; ++j) {
      if (at(j) != 0xD5 || at(j + 1) != 0xAA || at(j + 2) != 0xAD) continue;
      for (size_t k = 0; k < fieldBytes; ++k) field[k] = at(j + 3 + k);
      // 13-sector images keep sectors in address-field order.
      const int slot = five3 ? sec : order[sec];
      uint8_t* dest = out + static_cast<size_t>(slot) * kSectorBytes;
      if (five3 ? decode53(field, dest) : decode62(field, dest)) {
        found = static_cast<uint16_t>(found | (1u << slot));
      }
      break;
    }
  }
  return true;
}

DiskII::State DiskII::state() const {
  State s{};
  s.halfTrack = static_cast<int16_t>(halfTrack);
  s.phases = phases;
  s.motor = motor ? 1 : 0;
  s.q6 = q6 ? 1 : 0;
  s.q7 = q7 ? 1 : 0;
  s.latch = latch;
  s.position = static_cast<uint32_t>(position);
  return s;
}

void DiskII::restore(const State& s) {
  halfTrack = s.halfTrack < 0 ? 0 : (s.halfTrack > kTracks * 2 - 1 ? kTracks * 2 - 1 : s.halfTrack);
  phases = s.phases;
  motor = s.motor != 0;
  q6 = s.q6 != 0;
  q7 = s.q7 != 0;
  latch = s.latch;
  position = s.position < kTrackBytes ? s.position : 0;
}

}  // namespace apple2

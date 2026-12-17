// Host tests for the Apple II emulator: the 6502, the Disk II encoding and
// controller, the machine's memory map and soft switches, the video, the touch
// keyboard and the library's name rules. No Apple ROM is needed or used: the
// machine tests run small programs from a ROM image this file builds.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "Apple2Keyboard.h"
#include "Apple2Library.h"
#include "Apple2Machine.h"
#include "Apple2Video.h"
#include "Cpu6502.h"
#include "DiskII.h"

using namespace apple2;

static int checks = 0;
static int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

#define CHECK_EQ(a, b)                                                                             \
  do {                                                                                             \
    ++checks;                                                                                      \
    const long long va_ = static_cast<long long>(a);                                               \
    const long long vb_ = static_cast<long long>(b);                                               \
    if (va_ != vb_) {                                                                              \
      ++failures;                                                                                  \
      std::printf("FAIL %s:%d  %s == %s  (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, va_, vb_); \
    }                                                                                              \
  } while (0)

// --- a flat 64KB bus for the CPU alone ---------------------------------------

struct Flat {
  uint8_t m[65536] = {};
  static uint8_t rd(void* c, uint16_t a) { return static_cast<Flat*>(c)->m[a]; }
  static void wr(void* c, uint16_t a, uint8_t v) { static_cast<Flat*>(c)->m[a] = v; }
  Bus bus() {
    Bus b;
    b.read = &Flat::rd;
    b.write = &Flat::wr;
    b.ctx = this;
    return b;
  }
  void load(uint16_t at, std::initializer_list<uint8_t> bytes) {
    for (uint8_t b : bytes) m[at++] = b;
  }
};

static std::unique_ptr<Flat> flatAt(uint16_t start) {
  auto f = std::make_unique<Flat>();
  f->m[0xFFFC] = static_cast<uint8_t>(start);
  f->m[0xFFFD] = static_cast<uint8_t>(start >> 8);
  return f;
}

static void testCpuBasics() {
  auto f = flatAt(0x0200);
  // LDA #$50; ADC #$50 -> $A0, V and N set, C clear.
  f->load(0x0200, {0x18, 0xA9, 0x50, 0x69, 0x50, 0x00});
  Cpu6502 cpu(f->bus());
  cpu.reset();
  cpu.step();
  cpu.step();
  cpu.step();
  CHECK_EQ(cpu.a, 0xA0);
  CHECK((cpu.p & Cpu6502::V) != 0);
  CHECK((cpu.p & Cpu6502::N) != 0);
  CHECK((cpu.p & Cpu6502::C) == 0);

  // $FF + $01 = $00 with carry and zero.
  f->load(0x0300, {0x18, 0xA9, 0xFF, 0x69, 0x01});
  cpu.pc = 0x0300;
  cpu.step();
  cpu.step();
  cpu.step();
  CHECK_EQ(cpu.a, 0x00);
  CHECK((cpu.p & Cpu6502::C) != 0);
  CHECK((cpu.p & Cpu6502::Z) != 0);
  CHECK((cpu.p & Cpu6502::V) == 0);

  // SBC: $50 - $F0 = $60, borrow (C clear), V clear.
  f->load(0x0310, {0x38, 0xA9, 0x50, 0xE9, 0xF0});
  cpu.pc = 0x0310;
  cpu.step();
  cpu.step();
  cpu.step();
  CHECK_EQ(cpu.a, 0x60);
  CHECK((cpu.p & Cpu6502::C) == 0);
  CHECK((cpu.p & Cpu6502::V) == 0);
  // $D0 - $70 = $60 with V set (negative minus positive gives positive).
  f->load(0x0320, {0x38, 0xA9, 0xD0, 0xE9, 0x70});
  cpu.pc = 0x0320;
  cpu.step();
  cpu.step();
  cpu.step();
  CHECK_EQ(cpu.a, 0x60);
  CHECK((cpu.p & Cpu6502::V) != 0);
  CHECK((cpu.p & Cpu6502::C) != 0);
}

static void testCpuDecimal() {
  auto f = flatAt(0x0200);
  Cpu6502 cpu(f->bus());
  cpu.reset();
  struct Case {
    uint8_t op;  // 0x69 ADC or 0xE9 SBC
    uint8_t carryIn;
    uint8_t a;
    uint8_t v;
    uint8_t result;
    uint8_t carryOut;
  };
  const Case cases[] = {
      {0x69, 0, 0x15, 0x27, 0x42, 0}, {0x69, 0, 0x99, 0x01, 0x00, 1}, {0x69, 1, 0x58, 0x46, 0x05, 1},
      {0x69, 0, 0x12, 0x34, 0x46, 0}, {0xE9, 1, 0x42, 0x15, 0x27, 1}, {0xE9, 1, 0x00, 0x01, 0x99, 0},
      {0xE9, 0, 0x46, 0x12, 0x33, 1}, {0xE9, 1, 0x40, 0x13, 0x27, 1},
  };
  for (const Case& c : cases) {
    f->load(0x0400, {0xF8, static_cast<uint8_t>(c.carryIn ? 0x38 : 0x18), 0xA9, c.a, c.op, c.v, 0xD8});
    cpu.pc = 0x0400;
    for (int i = 0; i < 5; ++i) cpu.step();
    CHECK_EQ(cpu.a, c.result);
    CHECK_EQ((cpu.p & Cpu6502::C) != 0, c.carryOut);
    CHECK((cpu.p & Cpu6502::D) == 0);
  }
}

static void testCpuControlFlow() {
  auto f = flatAt(0x0200);
  Cpu6502 cpu(f->bus());
  cpu.reset();

  // JMP ($10FF) reads the high byte from $1000, not $1100.
  f->m[0x10FF] = 0x34;
  f->m[0x1000] = 0x12;
  f->m[0x1100] = 0x99;
  f->load(0x0200, {0x6C, 0xFF, 0x10});
  cpu.pc = 0x0200;
  CHECK_EQ(cpu.step(), 5);
  CHECK_EQ(cpu.pc, 0x1234);

  // JSR pushes the address of its last byte; RTS returns past it.
  f->load(0x0300, {0x20, 0x00, 0x05, 0xEA});
  f->load(0x0500, {0x60});
  cpu.pc = 0x0300;
  cpu.sp = 0xFF;
  CHECK_EQ(cpu.step(), 6);
  CHECK_EQ(cpu.pc, 0x0500);
  CHECK_EQ(f->m[0x01FF], 0x03);
  CHECK_EQ(f->m[0x01FE], 0x02);
  CHECK_EQ(cpu.step(), 6);
  CHECK_EQ(cpu.pc, 0x0303);

  // BRK skips its padding byte, pushes B, and RTI comes back past it.
  f->m[0xFFFE] = 0x00;
  f->m[0xFFFF] = 0x06;
  f->load(0x0600, {0x40});
  f->load(0x0310, {0x00, 0xFF, 0xEA});
  cpu.pc = 0x0310;
  cpu.p = Cpu6502::U;
  CHECK_EQ(cpu.step(), 7);
  CHECK_EQ(cpu.pc, 0x0600);
  CHECK((f->m[0x0100 | static_cast<uint8_t>(cpu.sp + 1)] & Cpu6502::B) != 0);
  CHECK((cpu.p & Cpu6502::I) != 0);
  cpu.step();
  CHECK_EQ(cpu.pc, 0x0312);
  CHECK((cpu.p & Cpu6502::I) == 0);

  // Branch timing: 2 not taken, 3 taken, 4 taken across a page.
  f->load(0x0700, {0xA9, 0x01, 0xF0, 0x10, 0xD0, 0x02});
  cpu.pc = 0x0700;
  cpu.step();
  CHECK_EQ(cpu.step(), 2);
  CHECK_EQ(cpu.step(), 3);
  CHECK_EQ(cpu.pc, 0x0708);
  f->load(0x07F0, {0xD0, 0x20});
  cpu.pc = 0x07F0;
  CHECK_EQ(cpu.step(), 4);
  CHECK_EQ(cpu.pc, 0x0812);

  // An indexed read across a page costs a cycle; a store never does.
  f->load(0x0900, {0xA2, 0x01, 0xBD, 0xFF, 0x10, 0x9D, 0xFF, 0x10});
  cpu.pc = 0x0900;
  cpu.step();
  CHECK_EQ(cpu.step(), 5);
  CHECK_EQ(cpu.step(), 5);

  // PHP pushes B and U; PLP leaves B out of P.
  f->load(0x0A00, {0x08, 0x28});
  cpu.pc = 0x0A00;
  cpu.p = Cpu6502::U | Cpu6502::C;
  cpu.step();
  CHECK_EQ(f->m[0x0100 | static_cast<uint8_t>(cpu.sp + 1)], Cpu6502::U | Cpu6502::C | Cpu6502::B);
  cpu.step();
  CHECK_EQ(cpu.p, Cpu6502::U | Cpu6502::C);

  // Undocumented NOPs keep the program counter in step.
  f->load(0x0B00, {0x0C, 0x00, 0x00, 0x80, 0x00, 0x1A, 0x14, 0x00});
  cpu.pc = 0x0B00;
  cpu.step();
  CHECK_EQ(cpu.pc, 0x0B03);
  cpu.step();
  CHECK_EQ(cpu.pc, 0x0B05);
  cpu.step();
  CHECK_EQ(cpu.pc, 0x0B06);
  cpu.step();
  CHECK_EQ(cpu.pc, 0x0B08);
}

static void testCpuProgram() {
  // Sum 1..10 with a loop, store it, and shift/rotate through carry.
  auto f = flatAt(0x0200);
  f->load(0x0200, {
                      0xA9, 0x00,        // LDA #0
                      0xA2, 0x0A,        // LDX #10
                      0x18,              // loop: CLC
                      0x86, 0x10,        // STX $10
                      0x65, 0x10,        // ADC $10
                      0xCA,              // DEX
                      0xD0, 0xF8,        // BNE loop
                      0x85, 0x20,        // STA $20
                      0x38,              // SEC
                      0x6A,              // ROR A  (55 = $37 -> $9B, C=1)
                      0x85, 0x21,        // STA $21
                      0x26, 0x21,        // ROL $21 ($9B -> $37, C=1)
                      0x4C, 0x14, 0x02,  // JMP *
                  });
  Cpu6502 cpu(f->bus());
  cpu.reset();
  for (int i = 0; i < 200; ++i) cpu.step();
  CHECK_EQ(f->m[0x20], 55);
  CHECK_EQ(f->m[0x21], 0x37);
  CHECK((cpu.p & Cpu6502::C) != 0);
  CHECK_EQ(cpu.pc, 0x0214);
}

static void testFunctionalSuite() {
  // Klaus Dormann's suite, when the developer has it. It traps (jumps to
  // itself) on failure, and reaches $3469 on success.
  const char* path = std::getenv("A2_FUNCTIONAL_TEST");
  if (path == nullptr || path[0] == '\0') {
    std::printf("SKIP functional suite: set A2_FUNCTIONAL_TEST to 6502_functional_test.bin to run it\n");
    return;
  }
  FILE* fp = std::fopen(path, "rb");
  if (fp == nullptr) {
    std::printf("SKIP functional suite: cannot open %s\n", path);
    return;
  }
  auto f = std::make_unique<Flat>();
  const size_t got = std::fread(f->m, 1, sizeof(f->m), fp);
  std::fclose(fp);
  CHECK_EQ(got, 65536);
  Cpu6502 cpu(f->bus());
  cpu.pc = 0x0400;
  uint16_t last = 0;
  for (long i = 0; i < 100000000L; ++i) {
    last = cpu.pc;
    cpu.step();
    if (cpu.pc == last) break;
  }
  std::printf("functional suite stopped at $%04X\n", cpu.pc);
  CHECK_EQ(cpu.pc, 0x3469);
}

// --- Disk II ---------------------------------------------------------------

static void testWriteTable() {
  int prev = -1;
  for (int i = 0; i < 64; ++i) {
    const int v = DiskII::kWrite62[i];
    CHECK(v > prev);
    CHECK(v != 0xD5 && v != 0xAA);
    CHECK((v & 0x80) != 0);
    prev = v;
  }
  // The rule the table encodes: high bit set, at most one pair of adjacent
  // zeros, at least one pair of adjacent ones below the high bit. Exactly 64
  // bytes pass once D5 and AA, the reserved marks, are taken out.
  int pass = 0;
  for (int v = 0x80; v < 0x100; ++v) {
    int zeroPairs = 0;
    bool twoOnes = false;
    for (int b = 0; b < 7; ++b) {
      const bool hi = (v >> (b + 1)) & 1;
      const bool lo = (v >> b) & 1;
      if (!hi && !lo) ++zeroPairs;
      if (hi && lo && b < 6) twoOnes = true;
    }
    if (zeroPairs <= 1 && twoOnes && v != 0xD5 && v != 0xAA) {
      bool inTable = false;
      for (int i = 0; i < 64; ++i) inTable = inTable || DiskII::kWrite62[i] == v;
      CHECK(inTable);
      ++pass;
    }
  }
  CHECK_EQ(pass, 64);
}

static void testEncodeRoundTrip() {
  uint8_t data[256];
  uint8_t enc[343];
  uint8_t back[256];
  for (int pattern = 0; pattern < 8; ++pattern) {
    uint32_t seed = 12345u + static_cast<uint32_t>(pattern) * 7919u;
    for (int i = 0; i < 256; ++i) {
      seed = seed * 1103515245u + 12345u;
      data[i] = pattern == 0 ? 0 : (pattern == 1 ? 0xFF : (pattern == 2 ? static_cast<uint8_t>(i) : (seed >> 16)));
    }
    DiskII::encode62(data, enc);
    for (int k = 0; k < 343; ++k) CHECK(enc[k] >= 0x96);
    CHECK(DiskII::decode62(enc, back));
    CHECK(std::memcmp(data, back, 256) == 0);
  }
  // A flipped byte is caught by the checksum.
  for (int i = 0; i < 256; ++i) data[i] = static_cast<uint8_t>(i * 3);
  DiskII::encode62(data, enc);
  enc[100] = enc[100] == 0x96 ? 0x97 : 0x96;
  CHECK(!DiskII::decode62(enc, back));
  // All zeros encode to $96 throughout: a value checkable by hand.
  std::memset(data, 0, sizeof(data));
  DiskII::encode62(data, enc);
  bool all96 = true;
  for (int k = 0; k < 343; ++k) all96 = all96 && enc[k] == 0x96;
  CHECK(all96);
}

// DOS 3.2's 5-and-3 encoding and its 13-sector disks.
static void testThirteenSector() {
  // The table: 32 bytes, rising, high bit set, no two zero bits in a row, and
  // never the D5/AA marks.
  for (int i = 0; i < 32; ++i) {
    const uint8_t v = DiskII::kWrite53[i];
    if (i > 0) CHECK(v > DiskII::kWrite53[i - 1]);
    CHECK((v & 0x80) != 0);
    CHECK(v != 0xD5 && v != 0xAA);
    bool pair = false;
    for (int b = 0; b < 7; ++b) pair = pair || ((v >> b) & 3) == 0;
    CHECK(!pair);
  }
  uint8_t data[256];
  uint8_t enc[411];
  uint8_t back[256];
  for (int pattern = 0; pattern < 8; ++pattern) {
    uint32_t seed = 777u + static_cast<uint32_t>(pattern) * 104729u;
    for (int i = 0; i < 256; ++i) {
      seed = seed * 1103515245u + 12345u;
      data[i] = pattern == 0 ? 0 : (pattern == 1 ? 0xFF : (pattern == 2 ? static_cast<uint8_t>(i) : (seed >> 16)));
    }
    DiskII::encode53(data, enc);
    bool valid = true;
    for (int k = 0; k < 411; ++k) valid = valid && enc[k] >= 0xAB;
    CHECK(valid);
    CHECK(DiskII::decode53(enc, back));
    CHECK(std::memcmp(data, back, 256) == 0);
  }
  // Zeros encode to $AB throughout; a flipped byte fails the checksum.
  std::memset(data, 0, sizeof(data));
  DiskII::encode53(data, enc);
  bool allAB = true;
  for (int k = 0; k < 411; ++k) allAB = allAB && enc[k] == 0xAB;
  CHECK(allAB);
  for (int i = 0; i < 256; ++i) data[i] = static_cast<uint8_t>(i * 5 + 1);
  DiskII::encode53(data, enc);
  enc[200] = enc[200] == 0xAB ? 0xAD : 0xAB;
  CHECK(!DiskII::decode53(enc, back));
  // The values land where DOS 3.2's RWTS puts them: byte 0's top five bits
  // are the 205th value written (154 "three" values, then "five" values
  // with the last chunk of bytes first), and byte 255's low three bits are
  // the first value written.
  std::memset(data, 0, sizeof(data));
  data[0] = 0xF8;  // five value 31 at index 154 + 50
  DiskII::encode53(data, enc);
  CHECK_EQ(enc[204], DiskII::kWrite53[31]);
  CHECK_EQ(enc[205], DiskII::kWrite53[31]);  // XOR back to zero after it
  std::memset(data, 0, sizeof(data));
  data[255] = 0x05;
  DiskII::encode53(data, enc);
  CHECK_EQ(enc[0], DiskII::kWrite53[5]);

  // A .d13 image: every track decodes back to what went in, and the drive
  // knows it for a 13-sector disk.
  std::vector<uint8_t> image(DiskII::kImage13Bytes);
  for (size_t i = 0; i < image.size(); ++i) image[i] = static_cast<uint8_t>((i * 13) ^ (i >> 8));
  std::vector<uint8_t> nib(DiskII::kNibBytes);
  DiskII d;
  d.attachBuffer(nib.data());
  CHECK(!d.insert(image.data(), image.size() - 1, DiskFormat::Thirteen, false));
  CHECK(d.insert(image.data(), image.size(), DiskFormat::Thirteen, false));
  CHECK(d.thirteenSector());
  CHECK_EQ(d.sectorsPerTrack(), 13);
  std::vector<uint8_t> trackBack(13 * 256);
  bool allTracks = true;
  for (int t = 0; t < DiskII::kTracks; ++t) {
    uint16_t found = 0;
    CHECK(d.decodeTrack(t, trackBack.data(), found));
    allTracks = allTracks && found == 0x1FFF &&
                std::memcmp(trackBack.data(), image.data() + static_cast<size_t>(t) * 13 * 256, 13 * 256) == 0;
  }
  CHECK(allTracks);

  // Around the track the sectors come in DOS 3.2's order: 0, 10, 7, 4, ...
  d.access(0x9, false, 0);
  d.access(0xE, false, 0);
  int order[3] = {-1, -1, -1};
  int seen = 0;
  for (size_t i = 0; i < DiskII::kTrackBytes && seen < 3; ++i) {
    if (d.access(0xC, false, 0) != 0xD5 || d.access(0xC, false, 0) != 0xAA || d.access(0xC, false, 0) != 0xB5) {
      continue;
    }
    uint8_t f[6];
    for (uint8_t& b : f) b = d.access(0xC, false, 0);
    order[seen++] = ((f[4] << 1) | 1) & f[5];
  }
  CHECK_EQ(order[0], 0);
  CHECK_EQ(order[1], 10);
  CHECK_EQ(order[2], 7);

  // A .nib of a 13-sector disk is known by its marks; a 16-sector one is not.
  std::vector<uint8_t> raw(nib);
  CHECK(d.insert(raw.data(), raw.size(), DiskFormat::Nib, false));
  CHECK(d.thirteenSector());
  std::vector<uint8_t> image16(DiskII::kImageBytes, 0x42);
  CHECK(d.insert(image16.data(), image16.size(), DiskFormat::DosOrder, false));
  CHECK(!d.thirteenSector());
  raw.assign(nib.begin(), nib.end());
  CHECK(d.insert(raw.data(), raw.size(), DiskFormat::Nib, false));
  CHECK(!d.thirteenSector());
}

static std::vector<uint8_t> markedImage() {
  std::vector<uint8_t> image(DiskII::kImageBytes);
  for (int t = 0; t < DiskII::kTracks; ++t) {
    for (int s = 0; s < 16; ++s) {
      uint8_t* sec = image.data() + (static_cast<size_t>(t) * 16 + s) * 256;
      for (int i = 0; i < 256; ++i) sec[i] = static_cast<uint8_t>(t * 16 + s + i * 7);
      sec[0] = static_cast<uint8_t>(t);
      sec[1] = static_cast<uint8_t>(s);
    }
  }
  return image;
}

// Steps the head from where it is to `target` the way DOS's RWTS does: the
// next phase on, the previous one off, one half-track at a time.
static void seek(DiskII& d, int& halfTrack, int target) {
  while (halfTrack != target * 2) {
    const int next = halfTrack < target * 2 ? halfTrack + 1 : halfTrack - 1;
    d.access(static_cast<uint8_t>(((next & 3) << 1) | 1), false, 0);
    d.access(static_cast<uint8_t>((halfTrack & 3) << 1), false, 0);
    halfTrack = next;
  }
}

// Reads nibbles until an address field for `sector` on the current track has
// gone by, then returns with the head just after its epilogue. False if it is
// not found in two revolutions.
static bool findSector(DiskII& d, int sector, int& trackOut) {
  const auto nibble = [&]() { return d.access(0xC, false, 0); };
  for (size_t i = 0; i < DiskII::kTrackBytes * 2; ++i) {
    if (nibble() != 0xD5) continue;
    if (nibble() != 0xAA) continue;
    if (nibble() != 0x96) continue;
    uint8_t f[8];
    for (uint8_t& b : f) b = nibble();
    const auto d44 = [&](int k) { return static_cast<uint8_t>(((f[k] << 1) | 1) & f[k + 1]); };
    trackOut = d44(2);
    if (d44(4) != sector) continue;
    nibble();
    nibble();
    nibble();
    return true;
  }
  return false;
}

static void testDiskImage() {
  std::vector<uint8_t> nib(DiskII::kNibBytes);
  DiskII d;
  d.attachBuffer(nib.data());
  const std::vector<uint8_t> image = markedImage();
  CHECK(!d.insert(image.data(), image.size() - 1, DiskFormat::DosOrder, false));
  for (DiskFormat fmt : {DiskFormat::DosOrder, DiskFormat::ProdosOrder}) {
    CHECK(d.insert(image.data(), image.size(), fmt, false));
    std::vector<uint8_t> back(4096);
    bool allTracks = true;
    for (int t = 0; t < DiskII::kTracks; ++t) {
      uint16_t found = 0;
      CHECK(d.decodeTrack(t, back.data(), found));
      allTracks = allTracks && found == 0xFFFF &&
                  std::memcmp(back.data(), image.data() + static_cast<size_t>(t) * 4096, 4096) == 0;
    }
    CHECK(allTracks);
  }

  // Through the controller, the way RWTS reads: motor on, seek to track 17,
  // find physical sector 3, read its data field and decode it.
  CHECK(d.insert(image.data(), image.size(), DiskFormat::DosOrder, false));
  d.access(0x9, false, 0);  // motor on
  d.access(0xE, false, 0);  // read mode
  int half = 0;
  seek(d, half, 17);
  CHECK_EQ(d.track(), 17);
  int trk = -1;
  CHECK(findSector(d, 3, trk));
  CHECK_EQ(trk, 17);
  uint8_t field[343];
  bool prologue = false;
  for (int i = 0; i < 64 && !prologue; ++i) {
    if (d.access(0xC, false, 0) == 0xD5 && d.access(0xC, false, 0) == 0xAA && d.access(0xC, false, 0) == 0xAD) {
      prologue = true;
    }
  }
  CHECK(prologue);
  for (uint8_t& b : field) b = d.access(0xC, false, 0);
  uint8_t sector[256];
  CHECK(DiskII::decode62(field, sector));
  // Physical 3 holds DOS logical sector 6.
  CHECK_EQ(sector[0], 17);
  CHECK_EQ(sector[1], DiskII::kDosOrder[3]);

  // Write-protect sense: Q6 high, then reading Q7L shows bit 7.
  d.access(0xD, false, 0);
  CHECK_EQ(d.access(0xE, false, 0) & 0x80, 0);
  CHECK(d.insert(image.data(), image.size(), DiskFormat::DosOrder, true));
  d.access(0xD, false, 0);
  CHECK_EQ(d.access(0xE, false, 0) & 0x80, 0x80);
}

static void testDiskWrite() {
  std::vector<uint8_t> nib(DiskII::kNibBytes);
  DiskII d;
  d.attachBuffer(nib.data());
  const std::vector<uint8_t> image = markedImage();
  CHECK(d.insert(image.data(), image.size(), DiskFormat::DosOrder, false));
  d.access(0x9, false, 0);
  d.access(0xE, false, 0);
  int half = 0;
  seek(d, half, 5);
  int trk = -1;
  CHECK(findSector(d, 9, trk));

  // Rewrite physical sector 9's data field as DOS does: write mode, a few
  // sync bytes, the prologue, 343 encoded bytes, the epilogue.
  uint8_t fresh[256];
  for (int i = 0; i < 256; ++i) fresh[i] = static_cast<uint8_t>(0xA5 ^ i);
  uint8_t enc[343];
  DiskII::encode62(fresh, enc);
  const auto put = [&](uint8_t b) {
    d.access(0xD, true, b);   // STA $C08D,X: load the latch
    d.access(0xC, false, 0);  // ORA $C08C,X: shift it out
  };
  d.access(0xD, false, 0);    // LDA $C08D,X: Q6 high
  d.access(0xE, false, 0);    // LDA $C08E,X: sense write-protect
  d.access(0xF, true, 0xFF);  // STA $C08F,X: write mode, latch loaded
  d.access(0xC, false, 0);
  for (int i = 0; i < 4; ++i) put(0xFF);
  put(0xD5);
  put(0xAA);
  put(0xAD);
  for (uint8_t b : enc) put(b);
  put(0xDE);
  put(0xAA);
  put(0xEB);
  d.access(0xE, false, 0);  // back to read mode

  CHECK_EQ(d.dirtyTracks(), 1ull << 5);
  std::vector<uint8_t> back(4096);
  uint16_t found = 0;
  CHECK(d.decodeTrack(5, back.data(), found));
  CHECK_EQ(found, 0xFFFF);
  const int logical = DiskII::kDosOrder[9];
  CHECK(std::memcmp(back.data() + logical * 256, fresh, 256) == 0);
  // Its neighbours are untouched.
  const int other = DiskII::kDosOrder[8];
  CHECK(std::memcmp(back.data() + other * 256, image.data() + (5 * 16 + other) * 256, 256) == 0);

  // A protected disk takes no writes.
  CHECK(d.insert(image.data(), image.size(), DiskFormat::DosOrder, true));
  d.access(0x9, false, 0);
  d.access(0xF, true, 0xFF);
  put(0x12);
  CHECK_EQ(d.dirtyTracks(), 0u);
}

// --- the machine -----------------------------------------------------------

// A 12KB "ROM" for $D000-$FFFF with `program` at $F000 and RESET pointing to
// it. Nothing of Apple's is in it.
static std::vector<uint8_t> testRom(std::initializer_list<uint8_t> program) {
  std::vector<uint8_t> rom(Machine::kRomBytes, 0xEA);
  size_t at = 0xF000 - 0xD000;
  for (uint8_t b : program) rom[at++] = b;
  rom[0xFFFC - 0xD000] = 0x00;
  rom[0xFFFD - 0xD000] = 0xF0;
  return rom;
}

static void testMachineText() {
  auto m = std::make_unique<Machine>();
  // Copy "HI!" (normal video, high bit set) to the top-left of the screen.
  const auto rom =
      testRom({0xA2, 0x00, 0xBD, 0x00, 0xF1, 0xF0, 0x06, 0x9D, 0x00, 0x04, 0xE8, 0xD0, 0xF5, 0x4C, 0x0D, 0xF0});
  std::vector<uint8_t> withMsg = rom;
  withMsg[0xF100 - 0xD000] = 0xC8;  // H
  withMsg[0xF101 - 0xD000] = 0xC9;  // I
  withMsg[0xF102 - 0xD000] = 0xA1;  // !
  withMsg[0xF103 - 0xD000] = 0x00;
  CHECK(!m->loadRom(withMsg.data(), withMsg.size() - 1));
  CHECK(m->loadRom(withMsg.data(), withMsg.size()));
  // A 16KB dump of $C000-$FFFF loads its top 12KB.
  std::vector<uint8_t> big(0x4000, 0);
  std::memcpy(big.data() + 0x1000, withMsg.data(), withMsg.size());
  CHECK(m->loadRom(big.data(), big.size()));
  m->powerOn();
  m->run(2000);
  CHECK_EQ(m->ram()[0x400], 0xC8);
  CHECK_EQ(m->ram()[0x402], 0xA1);
  CHECK(m->textMode());

  std::vector<uint8_t> frame(video::kFrameBytes);
  video::render(*m, frame.data());
  // The H's left stroke is dot 1 of the cell on every glyph row; its middle
  // bar is glyph row 3.
  for (int y = 0; y < 7; ++y) CHECK(video::dotAt(frame.data(), 1, y));
  for (int x = 1; x <= 5; ++x) CHECK(video::dotAt(frame.data(), x, 3));
  CHECK(!video::dotAt(frame.data(), 0, 3));
  CHECK(!video::dotAt(frame.data(), 6, 3));
  CHECK(!video::dotAt(frame.data(), 3, 0));
  // An inverse space is a solid block.
  std::vector<uint8_t> ram(m->ram(), m->ram() + Machine::kRamBytes);
  ram[0x403] = 0x20;  // inverse space
  video::renderText(ram.data(), false, 0, frame.data());
  bool solid = true;
  for (int y = 0; y < 8; ++y)
    for (int x = 21; x < 28; ++x) solid = solid && video::dotAt(frame.data(), x, y);
  CHECK(solid);
}

static void testMachineKeyboard() {
  auto m = std::make_unique<Machine>();
  // Wait for a key, store it at $0400+X, clear the strobe, loop.
  const auto rom =
      testRom({0xA2, 0x00, 0xAD, 0x00, 0xC0, 0x10, 0xFB, 0x9D, 0x00, 0x04, 0x8D, 0x10, 0xC0, 0xE8, 0x4C, 0x02, 0xF0});
  CHECK(m->loadRom(rom.data(), rom.size()));
  m->powerOn();
  m->run(500);
  m->pressKey('h');  // lower case arrives as the II+ sends it: capital
  m->pressKey('I');
  m->pressKey(Machine::kKeyReturn);
  CHECK(m->keyQueued());
  m->run(5000);
  CHECK_EQ(m->ram()[0x400], 'H' | 0x80);
  CHECK_EQ(m->ram()[0x401], 'I' | 0x80);
  CHECK_EQ(m->ram()[0x402], 0x8D);
  CHECK(!m->keyQueued());
}

static void testLanguageCard() {
  auto m = std::make_unique<Machine>();
  // LDA $C083 x2: read+write RAM, bank 2. Store $42 at $D000.
  // LDA $C08B x2: bank 1. Store $55 at $D000. LDA $C083: bank 2, read it back
  // to $0300. LDA $C082: ROM, read $D000 to $0301. LDA $C081 x2: read ROM,
  // write RAM; store $66 at $E000; LDA $C080: read RAM; $E000 to $0302.
  //
  // It runs from RAM at $0800, as real bank-switching code must: switching the
  // card in takes the ROM away from under a program running in it. The ROM's
  // own part copies it there and jumps to it.
  const uint8_t prog[] = {
      0xAD, 0x83, 0xC0, 0xAD, 0x83, 0xC0, 0xA9, 0x42, 0x8D, 0x00, 0xD0,  //
      0xAD, 0x8B, 0xC0, 0xAD, 0x8B, 0xC0, 0xA9, 0x55, 0x8D, 0x00, 0xD0,  //
      0xAD, 0x83, 0xC0, 0xAD, 0x00, 0xD0, 0x8D, 0x00, 0x03,              //
      0xAD, 0x82, 0xC0, 0xAD, 0x00, 0xD0, 0x8D, 0x01, 0x03,              //
      0xAD, 0x81, 0xC0, 0xAD, 0x81, 0xC0, 0xA9, 0x66, 0x8D, 0x00, 0xE0,  //
      0xAD, 0x80, 0xC0, 0xAD, 0x00, 0xE0, 0x8D, 0x02, 0x03,              //
      0xAD, 0x8A, 0xC0, 0xA9, 0x77, 0x8D, 0x00, 0xE0,                    // write-protected now
      0xAD, 0x80, 0xC0, 0xAD, 0x00, 0xE0, 0x8D, 0x03, 0x03,              //
      0x4C, 0x4D, 0x08,                                                  // JMP * (at $084D)
  };
  static_assert(sizeof(prog) == 0x50, "the JMP above must point at itself");
  // LDX #0; LDA $F100,X; STA $0800,X; INX; BNE; JMP $0800
  const auto rom = testRom({0xA2, 0x00, 0xBD, 0x00, 0xF1, 0x9D, 0x00, 0x08, 0xE8, 0xD0, 0xF7, 0x4C, 0x00, 0x08});
  std::vector<uint8_t> r = rom;
  r[0] = 0xAB;  // what $D000 holds in "ROM"
  std::memcpy(r.data() + (0xF100 - 0xD000), prog, sizeof(prog));
  CHECK(m->loadRom(r.data(), r.size()));
  m->powerOn();
  m->run(20000);  // the copy alone is about 3,600 cycles
  CHECK_EQ(m->ram()[0x300], 0x42);
  CHECK_EQ(m->ram()[0x301], 0xAB);
  CHECK_EQ(m->ram()[0x302], 0x66);
  CHECK_EQ(m->ram()[0x303], 0x66);
}

static void testVideoAddresses() {
  CHECK_EQ(video::textRowAddress(0, false), 0x400);
  CHECK_EQ(video::textRowAddress(1, false), 0x480);
  CHECK_EQ(video::textRowAddress(8, false), 0x428);
  CHECK_EQ(video::textRowAddress(16, false), 0x450);
  CHECK_EQ(video::textRowAddress(23, false), 0x7D0);
  CHECK_EQ(video::textRowAddress(0, true), 0x800);
  CHECK_EQ(video::hiresRowAddress(0, false), 0x2000);
  CHECK_EQ(video::hiresRowAddress(1, false), 0x2400);
  CHECK_EQ(video::hiresRowAddress(8, false), 0x2080);
  CHECK_EQ(video::hiresRowAddress(64, false), 0x2028);
  CHECK_EQ(video::hiresRowAddress(191, false), 0x3FD0);
  CHECK_EQ(video::hiresRowAddress(0, true), 0x4000);

  std::vector<uint8_t> ram(Machine::kRamBytes, 0);
  std::vector<uint8_t> frame(video::kFrameBytes, 0);
  ram[0x2000] = 0x01;  // leftmost dot of line 0
  ram[0x2027] = 0xC0;  // dot 6 of the last byte, colour bit ignored
  ram[0x3FD0] = 0x02;  // line 191, dot 1
  video::renderHires(ram.data(), false, 192, frame.data());
  CHECK(video::dotAt(frame.data(), 0, 0));
  CHECK(!video::dotAt(frame.data(), 1, 0));
  CHECK(video::dotAt(frame.data(), 39 * 7 + 6, 0));
  CHECK(!video::dotAt(frame.data(), 39 * 7 + 5, 0));
  CHECK(video::dotAt(frame.data(), 1, 191));

  // Lo-res: white is solid, black is empty.
  std::fill(frame.begin(), frame.end(), 0);
  ram[0x400] = 0x0F;  // top block white, bottom block black
  video::renderLores(ram.data(), false, 24, frame.data());
  bool white = true;
  bool black = true;
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 7; ++x) white = white && video::dotAt(frame.data(), x, y);
  for (int y = 4; y < 8; ++y)
    for (int x = 0; x < 7; ++x) black = black && !video::dotAt(frame.data(), x, y);
  CHECK(white);
  CHECK(black);
}

static void testPaddles() {
  auto m = std::make_unique<Machine>();
  // Trigger the timers, then read paddle 0 at once and after a long wait.
  const auto rom =
      testRom({0xAD, 0x70, 0xC0, 0xAD, 0x64, 0xC0, 0x8D, 0x00, 0x03, 0xA2, 0x00, 0xCA, 0xD0, 0xFD, 0xCA, 0xD0,
               0xFD, 0xAD, 0x64, 0xC0, 0x8D, 0x01, 0x03, 0xAD, 0x61, 0xC0, 0x8D, 0x02, 0x03, 0x4C, 0x1D, 0xF0});
  CHECK(m->loadRom(rom.data(), rom.size()));
  m->powerOn();
  m->setButton(0, true);
  m->run(5000);
  CHECK_EQ(m->ram()[0x300] & 0x80, 0x80);
  CHECK_EQ(m->ram()[0x301] & 0x80, 0x00);
  CHECK_EQ(m->ram()[0x302] & 0x80, 0x80);
}

static void testSaveState() {
  auto m = std::make_unique<Machine>();
  const auto rom = testRom({0xE6, 0x10, 0x4C, 0x00, 0xF0});
  CHECK(m->loadRom(rom.data(), rom.size()));
  m->powerOn();
  m->run(1000);
  std::vector<uint8_t> blob(Machine::stateSize());
  CHECK_EQ(m->saveState(blob.data(), blob.size()), blob.size());
  const uint8_t counter = m->ram()[0x10];
  const uint16_t pc = m->cpu().pc;
  m->run(1000);
  CHECK(m->ram()[0x10] != counter);
  CHECK(m->loadState(blob.data(), blob.size()));
  CHECK_EQ(m->ram()[0x10], counter);
  CHECK_EQ(m->cpu().pc, pc);
  // A wrong magic or a short blob is refused.
  blob[0] ^= 0xFF;
  CHECK(!m->loadState(blob.data(), blob.size()));
  blob[0] ^= 0xFF;
  CHECK(!m->loadState(blob.data(), blob.size() - 1));
}

static void testMachineDiskBoot() {
  // A "boot PROM" of our own in slot 6 that seeks nothing and reads the first
  // address field it meets on track 0, leaving its sector number at $0300.
  // It proves the slot ROM is mapped and the controller is wired to $C0E0.
  auto m = std::make_unique<Machine>();
  std::vector<uint8_t> nib(DiskII::kNibBytes);
  m->disk().attachBuffer(nib.data());
  const std::vector<uint8_t> image = markedImage();
  CHECK(m->disk().insert(image.data(), image.size(), DiskFormat::DosOrder, false));
  std::vector<uint8_t> prom(256, 0xEA);
  const uint8_t code[] = {
      0xAD, 0xE9, 0xC0,                                                              // motor on
      0xAD, 0xEE, 0xC0,                                                              // read mode
      0xAD, 0xEC, 0xC0, 0x10, 0xFB, 0xC9, 0xD5, 0xD0, 0xF7,                          // find D5
      0xAD, 0xEC, 0xC0, 0x10, 0xFB, 0xC9, 0xAA, 0xD0, 0xEE,                          // AA
      0xAD, 0xEC, 0xC0, 0x10, 0xFB, 0xC9, 0x96, 0xD0, 0xE5,                          // 96
      0xA0, 0x04,                                                                    // skip vol, trk
      0xAD, 0xEC, 0xC0, 0x10, 0xFB, 0x88, 0xD0, 0xF8,                                //
      0xAD, 0xEC, 0xC0, 0x10, 0xFB, 0x38, 0x2A, 0x85, 0x00,                          // sector, 4-and-4
      0xAD, 0xEC, 0xC0, 0x10, 0xFB, 0x25, 0x00, 0x8D, 0x00, 0x03, 0x4C, 0x3E, 0xC6,  // JMP *
  };
  std::memcpy(prom.data(), code, sizeof(code));
  CHECK(!m->loadDiskRom(prom.data(), 255));
  CHECK(m->loadDiskRom(prom.data(), prom.size()));
  const auto rom = testRom({0x4C, 0x00, 0xC6});
  CHECK(m->loadRom(rom.data(), rom.size()));
  m->powerOn();
  m->run(20000);
  CHECK_EQ(m->ram()[0x300], 0);  // the first sector after gap 1 is physical 0
  CHECK(m->disk().motorOn());

  // Both boot PROMs: $C600 shows the one selected, so a 13-sector disk boots
  // from its own.
  std::vector<uint8_t> prom13(256, 0x13);
  CHECK(!m->hasDiskRom(true));
  CHECK(m->loadDiskRom(prom13.data(), prom13.size(), true));
  CHECK(m->hasDiskRom(true));
  CHECK(m->hasDiskRom(false));
  m->selectDiskRom(true);
  CHECK_EQ(m->peek(0xC6FF), 0x13);
  m->selectDiskRom(false);
  CHECK_EQ(m->peek(0xC6FF), 0xEA);
}

// --- keyboard and library ----------------------------------------------------

static void testLayout() {
  CHECK_EQ(layout::dotX(0), 0);
  CHECK_EQ(layout::dotX(7), 12);
  CHECK_EQ(layout::dotX(280), 480);
  int total = 0;
  for (int d = 0; d < 280; ++d) {
    CHECK_EQ(layout::dotX(d), total);
    total += layout::dotWidth(d);
  }
  CHECK_EQ(total, layout::kPanelWidth);

  for (bool sym : {false, true}) {
    kbd::Key keys[kbd::kMaxKeys];
    const int n = kbd::build(sym, keys, kbd::kMaxKeys);
    CHECK_EQ(n, 48);
    // DEL is the backspace: the same code as the left arrow.
    bool sawDel = false;
    for (int i = 0; i < n; ++i) {
      if (std::strcmp(keys[i].label, "DEL") == 0) {
        sawDel = true;
        CHECK_EQ(keys[i].code, Machine::kKeyLeft);
      }
    }
    CHECK(sawDel);
    for (int i = 0; i < n; ++i) {
      CHECK(keys[i].x >= 0 && keys[i].x + keys[i].w <= layout::kPanelWidth);
      CHECK(keys[i].y >= layout::kKeyboardTop && keys[i].y + keys[i].h <= layout::kPanelHeight);
      CHECK(keys[i].w > 30 && keys[i].h > 50);
      if (keys[i].code != kbd::kNone) {
        const kbd::Key* k = kbd::hit(keys, n, keys[i].x + keys[i].w / 2, keys[i].y + keys[i].h / 2);
        CHECK(k == &keys[i]);
      }
    }
    // The bottom row spans the panel exactly.
    CHECK_EQ(keys[n - 1].x + keys[n - 1].w + layout::kKeyGap / 2, layout::kPanelWidth);
    CHECK(kbd::hit(keys, n, 240, layout::kStatusTop + 4) == nullptr);
  }

  bool ctrl = false;
  CHECK_EQ(kbd::press('A', ctrl), 'A');
  CHECK_EQ(kbd::press(kbd::kCtrl, ctrl), 0);
  CHECK(ctrl);
  CHECK_EQ(kbd::press('C', ctrl), 0x03);
  CHECK(!ctrl);
  CHECK_EQ(kbd::press(kbd::kCtrl, ctrl), 0);
  CHECK_EQ(kbd::press('1', ctrl), '1');
  CHECK(!ctrl);
  CHECK_EQ(kbd::press(kbd::kSym, ctrl), 0);
}

static void testLibrary() {
  using namespace library;
  CHECK(isDiskFilename("OREGON.DSK"));
  CHECK(isDiskFilename("game.do"));
  CHECK(isDiskFilename("prodos.PO"));
  CHECK(isDiskFilename("raw.nib"));
  CHECK(isDiskFilename("DOS32.D13"));
  CHECK(!isDiskFilename("readme.txt"));
  CHECK(!isDiskFilename("._OREGON.DSK"));
  CHECK(!isDiskFilename("dsk"));
  CHECK(isRomFilename("APPLE2PLUS.ROM"));
  CHECK(!isRomFilename("rom"));
  CHECK(romKindForSize(12288) == RomKind::Main);
  CHECK(romKindForSize(16384) == RomKind::Main);
  CHECK(romKindForSize(256) == RomKind::Disk);
  CHECK(romKindForSize(2048) == RomKind::None);
  CHECK(formatFor("a.dsk", DiskII::kImageBytes) == DiskFormat::DosOrder);
  CHECK(formatFor("a.DO", DiskII::kImageBytes) == DiskFormat::DosOrder);
  CHECK(formatFor("a.po", DiskII::kImageBytes) == DiskFormat::ProdosOrder);
  CHECK(formatFor("a.nib", DiskII::kNibBytes) == DiskFormat::Nib);
  CHECK(formatFor("a.nib", DiskII::kImageBytes) == DiskFormat::None);
  CHECK(formatFor("a.dsk", 800 * 1024) == DiskFormat::None);
  CHECK(formatFor("a.d13", DiskII::kImage13Bytes) == DiskFormat::Thirteen);
  CHECK(formatFor("a.dsk", DiskII::kImage13Bytes) == DiskFormat::Thirteen);
  CHECK(formatFor("a.po", DiskII::kImage13Bytes) == DiskFormat::None);
  CHECK(formatFor("a.d13", DiskII::kImageBytes) == DiskFormat::None);

  // The two boot PROMs, told apart by the mark their address search wants.
  std::vector<uint8_t> p16(256, 0xEA);
  std::vector<uint8_t> p13(256, 0xEA);
  p16[0x40] = 0xC9;
  p16[0x41] = 0x96;
  p13[0x40] = 0xC9;
  p13[0x41] = 0xB5;
  CHECK(!isThirteenSectorProm(p16.data(), p16.size(), "disk2.rom"));
  CHECK(isThirteenSectorProm(p13.data(), p13.size(), "disk2.rom"));
  CHECK(!isThirteenSectorProm(p16.data(), p16.size(), "disk2-13.rom"));  // the code wins
  const std::vector<uint8_t> blank(256, 0xEA);
  CHECK(isThirteenSectorProm(blank.data(), blank.size(), "DISK2_13.ROM"));
  CHECK(!isThirteenSectorProm(blank.data(), blank.size(), "DISK2.ROM"));
  CHECK(!isThirteenSectorProm(p13.data(), 255, "x13.rom"));

  char path[kMaxPath];
  CHECK(statePathFor("/Games/Apple2/OREGON.dsk", path, sizeof(path)));
  CHECK(std::strcmp(path, "/Games/Apple2/OREGON.a2s") == 0);
  CHECK(statePathFor("/Games/Apple2/v1.2/NODOT", path, sizeof(path)));
  CHECK(std::strcmp(path, "/Games/Apple2/v1.2/NODOT.a2s") == 0);
  CHECK(!statePathFor("/Games/Apple2/OREGON.dsk", path, 10));

  auto lib = std::make_unique<Library>();
  CHECK(add(*lib, "zork.dsk", false));
  CHECK(add(*lib, "Aztec.DSK", true));
  CHECK(add(*lib, "lemonade.po", false));
  char longName[kMaxName + 8];
  std::memset(longName, 'x', sizeof(longName) - 1);
  longName[sizeof(longName) - 1] = '\0';
  CHECK(!add(*lib, longName, false));
  sortByName(*lib);
  CHECK_EQ(lib->count, 3);
  CHECK(std::strcmp(lib->disks[0].name, "Aztec.DSK") == 0);
  CHECK(lib->disks[0].hasState);
  CHECK(std::strcmp(lib->disks[2].name, "zork.dsk") == 0);

  // A collection copied in as a folder of its own keeps its folder in the path.
  auto box = std::make_unique<Library>();
  const int converted = addFolder(*box, "Apple - II (converted)");
  CHECK_EQ(converted, 0);
  CHECK(add(*box, "Zork I.dsk", false, converted));
  CHECK(add(*box, "Aztec.dsk", false));
  CHECK(!add(*box, "stray.dsk", false, 5));  // no such folder
  sortByName(*box);
  CHECK(pathFor(*box, 0, path, sizeof(path)));
  CHECK(std::strcmp(path, "/Games/Apple2/Aztec.dsk") == 0);
  CHECK(pathFor(*box, 1, path, sizeof(path)));
  CHECK(std::strcmp(path, "/Games/Apple2/Apple - II (converted)/Zork I.dsk") == 0);
  CHECK(!pathFor(*box, 1, path, 20));
  CHECK(!pathFor(*box, 2, path, sizeof(path)));
  for (int i = 1; i < kMaxFolders; ++i) CHECK(addFolder(*box, "more") == i);
  CHECK_EQ(addFolder(*box, "one too many"), -1);
  for (int i = box->count; i < kMaxDisks; ++i) CHECK(add(*box, "fill.dsk", false));
  CHECK(!add(*box, "full.dsk", false));
}

int main() {
  testCpuBasics();
  testCpuDecimal();
  testCpuControlFlow();
  testCpuProgram();
  testFunctionalSuite();
  testWriteTable();
  testEncodeRoundTrip();
  testThirteenSector();
  testDiskImage();
  testDiskWrite();
  testMachineText();
  testMachineKeyboard();
  testLanguageCard();
  testVideoAddresses();
  testPaddles();
  testSaveState();
  testMachineDiskBoot();
  testLayout();
  testLibrary();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}

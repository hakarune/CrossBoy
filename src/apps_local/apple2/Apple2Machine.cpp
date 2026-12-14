#include "Apple2Machine.h"

#include <cstring>

namespace apple2 {

Machine::Machine() : core(Bus{}) {
  bus.read = &Machine::busRead;
  bus.write = &Machine::busWrite;
  bus.ctx = this;
  core = Cpu6502(bus);
  std::memset(mem, 0, sizeof(mem));
  std::memset(card, 0, sizeof(card));
  std::memset(rom, 0xFF, sizeof(rom));
  std::memset(diskRom, 0xFF, sizeof(diskRom));
}

bool Machine::loadRom(const uint8_t* data, const size_t size) {
  if (data == nullptr) return false;
  if (size == kRomBytes) {
    std::memcpy(rom, data, kRomBytes);
  } else if (size == 0x4000) {
    std::memcpy(rom, data + 0x1000, kRomBytes);
  } else {
    return false;
  }
  romLoaded = true;
  return true;
}

bool Machine::loadDiskRom(const uint8_t* data, const size_t size, const bool thirteen) {
  if (data == nullptr || size != kDiskRomBytes) return false;
  const int which = thirteen ? 1 : 0;
  std::memcpy(diskRom[which], data, kDiskRomBytes);
  diskRomLoaded[which] = true;
  return true;
}

void Machine::powerOn() {
  std::memset(mem, 0, sizeof(mem));
  std::memset(card, 0, sizeof(card));
  cardRead = false;
  cardWrite = true;
  cardPrewrite = false;
  cardBank2 = true;
  text = true;
  mixed = false;
  pageTwo = false;
  hires = false;
  videoDirty = true;
  keyLatch = 0;
  keyStrobe = false;
  keyTail.store(keyHead.load());
  paddleTrigger = 0;
  core.a = core.x = core.y = 0;
  core.sp = 0xFF;
  core.p = Cpu6502::U | Cpu6502::I;
  core.reset();
}

void Machine::reset() {
  core.reset();
  videoDirty = true;
}

int Machine::run(const int cycles) {
  feedKey();
  return core.run(cycles);
}

void Machine::pressKey(uint8_t ascii) {
  // The II+ has no lower case: its keyboard sends capitals, and so does this.
  if (ascii >= 'a' && ascii <= 'z') ascii = static_cast<uint8_t>(ascii - 'a' + 'A');
  const int head = keyHead.load();
  const int next = (head + 1) % kKeyQueue;
  if (next == keyTail.load()) return;  // full: drop, as a real latch would
  keys[head] = static_cast<uint8_t>(ascii & 0x7F);
  keyHead.store(next);
}

void Machine::feedKey() {
  if (keyStrobe) return;
  const int tail = keyTail.load();
  if (tail == keyHead.load()) return;
  keyLatch = keys[tail];
  keyTail.store((tail + 1) % kKeyQueue);
  keyStrobe = true;
}

void Machine::setPaddle(const int n, const uint8_t value) {
  if (n >= 0 && n < 4) paddles[n] = value;
}

void Machine::setButton(const int n, const bool down) {
  if (n >= 0 && n < 3) buttons[n] = down;
}

bool Machine::takeVideoDirty() { return videoDirty.exchange(false); }

size_t Machine::cardOffset(const uint16_t addr) const {
  if (addr < 0xE000) return static_cast<size_t>(cardBank2 ? 0x0000 : 0x1000) + (addr - 0xD000u);
  return 0x2000u + (addr - 0xE000u);
}

void Machine::languageCard(const uint16_t addr, const bool isWrite) {
  // $C080-$C087 select the second 4KB bank at $D000, $C088-$C08F the first.
  // The low two bits: 0 read RAM, 1 read ROM + write RAM, 2 read ROM, 3 read
  // and write RAM. Writing needs the odd switch READ twice in a row, which is
  // the card's guard against a stray access trashing it.
  const uint8_t s = static_cast<uint8_t>(addr & 0x0F);
  cardBank2 = (s & 0x08) == 0;
  const uint8_t mode = static_cast<uint8_t>(s & 0x03);
  cardRead = mode == 0 || mode == 3;
  if (s & 0x01) {
    if (isWrite) {
      cardPrewrite = false;
    } else {
      if (cardPrewrite) cardWrite = true;
      cardPrewrite = true;
    }
  } else {
    cardWrite = false;
    cardPrewrite = false;
  }
}

uint8_t Machine::io(const uint16_t addr, const bool isWrite, const uint8_t value) {
  const uint8_t lo = static_cast<uint8_t>(addr & 0xFF);
  if (lo < 0x10) return static_cast<uint8_t>(keyLatch | (keyStrobe ? 0x80 : 0x00));
  if (lo < 0x20) {
    const uint8_t was = keyLatch;
    keyStrobe = false;
    feedKey();
    return was;
  }
  if (lo < 0x50) return 0;  // cassette, speaker, utility strobe: no sound here
  if (lo < 0x58) {
    switch (lo) {
      case 0x50:
        text = false;
        break;
      case 0x51:
        text = true;
        break;
      case 0x52:
        mixed = false;
        break;
      case 0x53:
        mixed = true;
        break;
      case 0x54:
        pageTwo = false;
        break;
      case 0x55:
        pageTwo = true;
        break;
      case 0x56:
        hires = false;
        break;
      default:
        hires = true;
        break;
    }
    videoDirty = true;
    return 0;
  }
  if (lo < 0x60) return 0;  // annunciators
  if (lo < 0x70) {
    const int n = lo & 0x07;
    if (n >= 1 && n <= 3) return buttons[n - 1] ? 0x80 : 0x00;
    if (n >= 4) {
      // The paddle's one-shot runs for about 11 cycles per unit of position.
      const uint64_t elapsed = core.cycles - paddleTrigger;
      return elapsed < static_cast<uint64_t>(paddles[n - 4]) * 11u ? 0x80 : 0x00;
    }
    return 0;
  }
  if (lo < 0x80) {
    paddleTrigger = core.cycles;
    return 0;
  }
  if (lo < 0x90) {
    languageCard(addr, isWrite);
    return 0;
  }
  if (lo >= 0xE0) return drive.access(static_cast<uint8_t>(lo & 0x0F), isWrite, value);
  return 0;
}

uint8_t Machine::busRead(void* ctx, const uint16_t addr) {
  auto* m = static_cast<Machine*>(ctx);
  if (addr < 0xC000) return m->mem[addr];
  if (addr < 0xC100) return m->io(addr, false, 0);
  if (addr < 0xD000) {
    if ((addr >> 8) == 0xC6 && m->diskRomLoaded[m->diskRomSel]) return m->diskRom[m->diskRomSel][addr & 0xFF];
    return 0xFF;
  }
  if (m->cardRead) return m->card[m->cardOffset(addr)];
  return m->rom[addr - 0xD000u];
}

void Machine::busWrite(void* ctx, const uint16_t addr, const uint8_t value) {
  auto* m = static_cast<Machine*>(ctx);
  if (addr < 0xC000) {
    m->mem[addr] = value;
    if ((addr >= 0x0400 && addr < 0x0C00) || (addr >= 0x2000 && addr < 0x6000)) m->videoDirty = true;
    return;
  }
  if (addr < 0xC100) {
    (void)m->io(addr, true, value);
    return;
  }
  if (addr >= 0xD000 && m->cardWrite) m->card[m->cardOffset(addr)] = value;
}

// --- save states -------------------------------------------------------------

namespace {

constexpr size_t kHeaderBytes = 4 + 4;
constexpr size_t kCpuBytes = 2 + 5 + 8;
constexpr size_t kFlagBytes = 10;
constexpr size_t kDiskBytes = 2 + 5 + 4;

struct Writer {
  uint8_t* p;
  void u8(uint8_t v) { *p++ = v; }
  void u16(uint16_t v) {
    u8(static_cast<uint8_t>(v));
    u8(static_cast<uint8_t>(v >> 8));
  }
  void u32(uint32_t v) {
    u16(static_cast<uint16_t>(v));
    u16(static_cast<uint16_t>(v >> 16));
  }
  void u64(uint64_t v) {
    u32(static_cast<uint32_t>(v));
    u32(static_cast<uint32_t>(v >> 32));
  }
  void bytes(const uint8_t* src, size_t n) {
    std::memcpy(p, src, n);
    p += n;
  }
};

struct Reader {
  const uint8_t* p;
  uint8_t u8() { return *p++; }
  uint16_t u16() {
    const uint16_t lo = u8();
    return static_cast<uint16_t>(lo | (u8() << 8));
  }
  uint32_t u32() {
    const uint32_t lo = u16();
    return lo | (static_cast<uint32_t>(u16()) << 16);
  }
  uint64_t u64() {
    const uint64_t lo = u32();
    return lo | (static_cast<uint64_t>(u32()) << 32);
  }
  void bytes(uint8_t* dst, size_t n) {
    std::memcpy(dst, p, n);
    p += n;
  }
};

}  // namespace

size_t Machine::stateSize() { return kHeaderBytes + kCpuBytes + kFlagBytes + kDiskBytes + kRamBytes + kCardBytes; }

size_t Machine::saveState(uint8_t* out, const size_t size) const {
  if (out == nullptr || size < stateSize()) return 0;
  Writer w{out};
  w.u32(kStateMagic);
  w.u32(kStateVersion);
  w.u16(core.pc);
  w.u8(core.a);
  w.u8(core.x);
  w.u8(core.y);
  w.u8(core.sp);
  w.u8(core.p);
  w.u64(core.cycles);
  w.u8(cardRead);
  w.u8(cardWrite);
  w.u8(cardPrewrite);
  w.u8(cardBank2);
  w.u8(text);
  w.u8(mixed);
  w.u8(pageTwo);
  w.u8(hires);
  w.u8(keyLatch);
  w.u8(keyStrobe);
  const DiskII::State d = drive.state();
  w.u16(static_cast<uint16_t>(d.halfTrack));
  w.u8(d.phases);
  w.u8(d.motor);
  w.u8(d.q6);
  w.u8(d.q7);
  w.u8(d.latch);
  w.u32(d.position);
  w.bytes(mem, kRamBytes);
  w.bytes(card, kCardBytes);
  return static_cast<size_t>(w.p - out);
}

bool Machine::loadState(const uint8_t* in, const size_t size) {
  if (in == nullptr || size < stateSize()) return false;
  Reader r{in};
  if (r.u32() != kStateMagic || r.u32() != kStateVersion) return false;
  core.pc = r.u16();
  core.a = r.u8();
  core.x = r.u8();
  core.y = r.u8();
  core.sp = r.u8();
  core.p = r.u8();
  core.cycles = r.u64();
  cardRead = r.u8() != 0;
  cardWrite = r.u8() != 0;
  cardPrewrite = r.u8() != 0;
  cardBank2 = r.u8() != 0;
  text = r.u8() != 0;
  mixed = r.u8() != 0;
  pageTwo = r.u8() != 0;
  hires = r.u8() != 0;
  keyLatch = r.u8();
  keyStrobe = r.u8() != 0;
  DiskII::State d{};
  d.halfTrack = static_cast<int16_t>(r.u16());
  d.phases = r.u8();
  d.motor = r.u8();
  d.q6 = r.u8();
  d.q7 = r.u8();
  d.latch = r.u8();
  d.position = r.u32();
  drive.restore(d);
  r.bytes(mem, kRamBytes);
  r.bytes(card, kCardBytes);
  paddleTrigger = 0;
  keyTail.store(keyHead.load());
  videoDirty = true;
  return true;
}

}  // namespace apple2

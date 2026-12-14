#pragma once

// An NMOS 6502, the Apple II's CPU. Written for CrossRetro (GPL-3.0-or-later).
//
// Freestanding: no Arduino, no display, no storage. Memory is reached through a
// Bus of two plain function pointers, so the same core runs on the device and
// in host-tests/apple2. Every documented opcode is here with its cycle count
// and page-crossing penalty, decimal mode behaves as the NMOS part does (Z from
// the binary sum, N and V from the intermediate), and JMP (ind) keeps the page
// wrap bug that real software depends on. The undocumented opcodes become NOPs
// of the right length, except LAX and SAX, which a few Apple II programs use.

#include <cstdint>

namespace apple2 {

struct Bus {
  uint8_t (*read)(void* ctx, uint16_t addr) = nullptr;
  void (*write)(void* ctx, uint16_t addr, uint8_t value) = nullptr;
  void* ctx = nullptr;
};

class Cpu6502 {
 public:
  enum Flag : uint8_t {
    C = 0x01,
    Z = 0x02,
    I = 0x04,
    D = 0x08,
    B = 0x10,
    U = 0x20,
    V = 0x40,
    N = 0x80,
  };

  uint16_t pc = 0;
  uint8_t a = 0;
  uint8_t x = 0;
  uint8_t y = 0;
  uint8_t sp = 0xFD;
  uint8_t p = U | I;
  // Total cycles run since reset(). The machine reads it for the paddle timers
  // and for pacing; it never wraps in practice (584,000 years at 1 MHz).
  uint64_t cycles = 0;

  explicit Cpu6502(const Bus& bus) : bus(bus) {}

  // The RESET line: the vector at $FFFC, interrupts masked. Registers other
  // than SP and P are left as they were, as on the real part.
  void reset();
  // Runs one instruction and returns the cycles it took.
  int step();
  // Runs instructions until at least `budget` cycles have passed; returns the
  // cycles actually run (the last instruction may overrun by up to six).
  int run(int budget);

  void irq();
  void nmi();

 private:
  Bus bus;

  uint8_t rd(uint16_t addr) { return bus.read(bus.ctx, addr); }
  void wr(uint16_t addr, uint8_t v) { bus.write(bus.ctx, addr, v); }
  uint8_t fetch() { return rd(pc++); }
  uint16_t fetch16() {
    const uint16_t lo = fetch();
    return static_cast<uint16_t>(lo | (fetch() << 8));
  }
  void push(uint8_t v) { wr(static_cast<uint16_t>(0x100 | sp--), v); }
  uint8_t pull() { return rd(static_cast<uint16_t>(0x100 | ++sp)); }
  void setZN(uint8_t v) { p = static_cast<uint8_t>((p & ~(Z | N)) | (v == 0 ? Z : 0) | (v & N)); }
  void setFlag(Flag f, bool on) { p = static_cast<uint8_t>(on ? (p | f) : (p & ~f)); }

  // Addressing modes. `extra` gains one when an indexed READ crosses a page.
  uint16_t zpX() { return static_cast<uint8_t>(fetch() + x); }
  uint16_t zpY() { return static_cast<uint8_t>(fetch() + y); }
  uint16_t absIdx(uint8_t idx, int& extra) {
    const uint16_t base = fetch16();
    const uint16_t addr = static_cast<uint16_t>(base + idx);
    if ((base ^ addr) & 0xFF00) ++extra;
    return addr;
  }
  uint16_t indX() {
    const uint8_t zp = static_cast<uint8_t>(fetch() + x);
    return static_cast<uint16_t>(rd(zp) | (rd(static_cast<uint8_t>(zp + 1)) << 8));
  }
  uint16_t indY(int& extra) {
    const uint8_t zp = fetch();
    const uint16_t base = static_cast<uint16_t>(rd(zp) | (rd(static_cast<uint8_t>(zp + 1)) << 8));
    const uint16_t addr = static_cast<uint16_t>(base + y);
    if ((base ^ addr) & 0xFF00) ++extra;
    return addr;
  }

  void adc(uint8_t v);
  void sbc(uint8_t v);
  void cmp(uint8_t reg, uint8_t v);
  uint8_t asl(uint8_t v);
  uint8_t lsr(uint8_t v);
  uint8_t rol(uint8_t v);
  uint8_t ror(uint8_t v);
  void bitTest(uint8_t v);  // BIT; not bit(), which Arduino.h defines as a macro
  int branch(bool taken);
  void interrupt(uint16_t vector, bool brk);
};

}  // namespace apple2

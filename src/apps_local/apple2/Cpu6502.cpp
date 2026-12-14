#include "Cpu6502.h"

namespace apple2 {

void Cpu6502::reset() {
  sp = static_cast<uint8_t>(sp - 3);
  p = static_cast<uint8_t>(p | I | U);
  pc = static_cast<uint16_t>(rd(0xFFFC) | (rd(0xFFFD) << 8));
  cycles += 7;
}

void Cpu6502::interrupt(const uint16_t vector, const bool brk) {
  push(static_cast<uint8_t>(pc >> 8));
  push(static_cast<uint8_t>(pc & 0xFF));
  push(static_cast<uint8_t>((p | U) & ~B) | (brk ? B : 0));
  p = static_cast<uint8_t>(p | I);
  pc = static_cast<uint16_t>(rd(vector) | (rd(static_cast<uint16_t>(vector + 1)) << 8));
}

void Cpu6502::irq() {
  if (p & I) return;
  interrupt(0xFFFE, false);
  cycles += 7;
}

void Cpu6502::nmi() {
  interrupt(0xFFFA, false);
  cycles += 7;
}

int Cpu6502::run(const int budget) {
  int done = 0;
  while (done < budget) done += step();
  return done;
}

void Cpu6502::adc(const uint8_t v) {
  const unsigned carry = p & C;
  if (p & D) {
    // The NMOS part: Z comes from the plain binary sum, N and V from the high
    // digit before its decimal adjust, C from after it.
    unsigned lo = (a & 0x0Fu) + (v & 0x0Fu) + carry;
    unsigned hi = (a >> 4u) + (v >> 4u);
    if (lo > 9) lo += 6;
    if (lo > 0x0F) ++hi;
    setFlag(Z, ((a + v + carry) & 0xFFu) == 0);
    setFlag(N, (hi & 0x08u) != 0);
    setFlag(V, (~(a ^ v) & (a ^ (hi << 4u)) & 0x80u) != 0);
    if (hi > 9) hi += 6;
    setFlag(C, hi > 0x0F);
    a = static_cast<uint8_t>((hi << 4u) | (lo & 0x0Fu));
    return;
  }
  const unsigned sum = a + v + carry;
  setFlag(V, (~(a ^ v) & (a ^ sum) & 0x80u) != 0);
  setFlag(C, sum > 0xFF);
  a = static_cast<uint8_t>(sum);
  setZN(a);
}

void Cpu6502::sbc(const uint8_t v) {
  const int borrow = (p & C) ? 0 : 1;
  const int diff = static_cast<int>(a) - static_cast<int>(v) - borrow;
  // Every flag comes from the binary subtraction, decimal mode or not.
  setFlag(V, ((a ^ v) & (a ^ static_cast<unsigned>(diff)) & 0x80u) != 0);
  setFlag(C, diff >= 0);
  setZN(static_cast<uint8_t>(diff));
  if (p & D) {
    int lo = (a & 0x0F) - (v & 0x0F) - borrow;
    int hi = (a >> 4) - (v >> 4);
    if (lo < 0) {
      lo -= 6;
      --hi;
    }
    if (hi < 0) hi -= 6;
    a = static_cast<uint8_t>((hi << 4) | (lo & 0x0F));
    return;
  }
  a = static_cast<uint8_t>(diff);
}

void Cpu6502::cmp(const uint8_t reg, const uint8_t v) {
  setFlag(C, reg >= v);
  setZN(static_cast<uint8_t>(reg - v));
}

uint8_t Cpu6502::asl(const uint8_t v) {
  setFlag(C, (v & 0x80) != 0);
  const uint8_t r = static_cast<uint8_t>(v << 1);
  setZN(r);
  return r;
}

uint8_t Cpu6502::lsr(const uint8_t v) {
  setFlag(C, (v & 0x01) != 0);
  const uint8_t r = static_cast<uint8_t>(v >> 1);
  setZN(r);
  return r;
}

uint8_t Cpu6502::rol(const uint8_t v) {
  const uint8_t r = static_cast<uint8_t>((v << 1) | (p & C));
  setFlag(C, (v & 0x80) != 0);
  setZN(r);
  return r;
}

uint8_t Cpu6502::ror(const uint8_t v) {
  const uint8_t r = static_cast<uint8_t>((v >> 1) | ((p & C) << 7));
  setFlag(C, (v & 0x01) != 0);
  setZN(r);
  return r;
}

void Cpu6502::bitTest(const uint8_t v) {
  setFlag(Z, (a & v) == 0);
  setFlag(N, (v & 0x80) != 0);
  setFlag(V, (v & 0x40) != 0);
}

int Cpu6502::branch(const bool taken) {
  const auto offset = static_cast<int8_t>(fetch());
  if (!taken) return 2;
  const uint16_t from = pc;
  pc = static_cast<uint16_t>(pc + offset);
  return ((from ^ pc) & 0xFF00) ? 4 : 3;
}

// The eight addressing modes of the ALU group (ORA AND EOR ADC LDA CMP SBC),
// laid out the way the opcode bits are: base + 01/05/09/0D/11/15/19/1D.
#define A2_GROUP1(BASE, EXPR)           \
  case (BASE) + 0x01: {                 \
    const uint8_t v = rd(indX());       \
    EXPR;                               \
    n = 6;                              \
    break;                              \
  }                                     \
  case (BASE) + 0x05: {                 \
    const uint8_t v = rd(fetch());      \
    EXPR;                               \
    n = 3;                              \
    break;                              \
  }                                     \
  case (BASE) + 0x09: {                 \
    const uint8_t v = fetch();          \
    EXPR;                               \
    n = 2;                              \
    break;                              \
  }                                     \
  case (BASE) + 0x0D: {                 \
    const uint8_t v = rd(fetch16());    \
    EXPR;                               \
    n = 4;                              \
    break;                              \
  }                                     \
  case (BASE) + 0x11: {                 \
    int e = 0;                          \
    const uint8_t v = rd(indY(e));      \
    EXPR;                               \
    n = 5 + e;                          \
    break;                              \
  }                                     \
  case (BASE) + 0x15: {                 \
    const uint8_t v = rd(zpX());        \
    EXPR;                               \
    n = 4;                              \
    break;                              \
  }                                     \
  case (BASE) + 0x19: {                 \
    int e = 0;                          \
    const uint8_t v = rd(absIdx(y, e)); \
    EXPR;                               \
    n = 4 + e;                          \
    break;                              \
  }                                     \
  case (BASE) + 0x1D: {                 \
    int e = 0;                          \
    const uint8_t v = rd(absIdx(x, e)); \
    EXPR;                               \
    n = 4 + e;                          \
    break;                              \
  }

// Read-modify-write on memory: zp, zp,X, abs, abs,X. The real part writes the
// unmodified value back before the new one, and so does this.
#define A2_RMW(OP_ZP, OP_ZPX, OP_ABS, OP_ABSX, FN) \
  case OP_ZP: {                                    \
    const uint16_t ad = fetch();                   \
    const uint8_t v = rd(ad);                      \
    wr(ad, v);                                     \
    wr(ad, FN(v));                                 \
    n = 5;                                         \
    break;                                         \
  }                                                \
  case OP_ZPX: {                                   \
    const uint16_t ad = zpX();                     \
    const uint8_t v = rd(ad);                      \
    wr(ad, v);                                     \
    wr(ad, FN(v));                                 \
    n = 6;                                         \
    break;                                         \
  }                                                \
  case OP_ABS: {                                   \
    const uint16_t ad = fetch16();                 \
    const uint8_t v = rd(ad);                      \
    wr(ad, v);                                     \
    wr(ad, FN(v));                                 \
    n = 6;                                         \
    break;                                         \
  }                                                \
  case OP_ABSX: {                                  \
    int e = 0;                                     \
    const uint16_t ad = absIdx(x, e);              \
    const uint8_t v = rd(ad);                      \
    wr(ad, v);                                     \
    wr(ad, FN(v));                                 \
    n = 7;                                         \
    break;                                         \
  }

int Cpu6502::step() {
  const auto inc = [this](uint8_t v) {
    ++v;
    setZN(v);
    return v;
  };
  const auto dec = [this](uint8_t v) {
    --v;
    setZN(v);
    return v;
  };
  const auto doAsl = [this](uint8_t v) { return asl(v); };
  const auto doLsr = [this](uint8_t v) { return lsr(v); };
  const auto doRol = [this](uint8_t v) { return rol(v); };
  const auto doRor = [this](uint8_t v) { return ror(v); };

  int n = 2;
  const uint8_t op = fetch();
  switch (op) {
    A2_GROUP1(0x00, (a = static_cast<uint8_t>(a | v), setZN(a)))
    A2_GROUP1(0x20, (a = static_cast<uint8_t>(a & v), setZN(a)))
    A2_GROUP1(0x40, (a = static_cast<uint8_t>(a ^ v), setZN(a)))
    A2_GROUP1(0x60, adc(v))
    A2_GROUP1(0xC0, cmp(a, v))
    A2_GROUP1(0xE0, sbc(v))
    // LDA, without its immediate-mode slot's twin: 0xA9 is in the group.
    A2_GROUP1(0xA0, (a = v, setZN(a)))

    // STA. 0x89 would be "STA #imm", which does not exist: an immediate NOP.
    case 0x81:
      wr(indX(), a);
      n = 6;
      break;
    case 0x85:
      wr(fetch(), a);
      n = 3;
      break;
    case 0x8D:
      wr(fetch16(), a);
      n = 4;
      break;
    case 0x91: {
      int e = 0;
      wr(indY(e), a);
      n = 6;
      break;
    }
    case 0x95:
      wr(zpX(), a);
      n = 4;
      break;
    case 0x99: {
      int e = 0;
      wr(absIdx(y, e), a);
      n = 5;
      break;
    }
    case 0x9D: {
      int e = 0;
      wr(absIdx(x, e), a);
      n = 5;
      break;
    }

      A2_RMW(0x06, 0x16, 0x0E, 0x1E, doAsl)
      A2_RMW(0x26, 0x36, 0x2E, 0x3E, doRol)
      A2_RMW(0x46, 0x56, 0x4E, 0x5E, doLsr)
      A2_RMW(0x66, 0x76, 0x6E, 0x7E, doRor)
      A2_RMW(0xC6, 0xD6, 0xCE, 0xDE, dec)
      A2_RMW(0xE6, 0xF6, 0xEE, 0xFE, inc)

    case 0x0A:
      a = asl(a);
      break;
    case 0x2A:
      a = rol(a);
      break;
    case 0x4A:
      a = lsr(a);
      break;
    case 0x6A:
      a = ror(a);
      break;

    // LDX / LDY
    case 0xA2:
      x = fetch();
      setZN(x);
      break;
    case 0xA6:
      x = rd(fetch());
      setZN(x);
      n = 3;
      break;
    case 0xB6:
      x = rd(zpY());
      setZN(x);
      n = 4;
      break;
    case 0xAE:
      x = rd(fetch16());
      setZN(x);
      n = 4;
      break;
    case 0xBE: {
      int e = 0;
      x = rd(absIdx(y, e));
      setZN(x);
      n = 4 + e;
      break;
    }
    case 0xA0:
      y = fetch();
      setZN(y);
      break;
    case 0xA4:
      y = rd(fetch());
      setZN(y);
      n = 3;
      break;
    case 0xB4:
      y = rd(zpX());
      setZN(y);
      n = 4;
      break;
    case 0xAC:
      y = rd(fetch16());
      setZN(y);
      n = 4;
      break;
    case 0xBC: {
      int e = 0;
      y = rd(absIdx(x, e));
      setZN(y);
      n = 4 + e;
      break;
    }

    // STX / STY
    case 0x86:
      wr(fetch(), x);
      n = 3;
      break;
    case 0x96:
      wr(zpY(), x);
      n = 4;
      break;
    case 0x8E:
      wr(fetch16(), x);
      n = 4;
      break;
    case 0x84:
      wr(fetch(), y);
      n = 3;
      break;
    case 0x94:
      wr(zpX(), y);
      n = 4;
      break;
    case 0x8C:
      wr(fetch16(), y);
      n = 4;
      break;

    // CPX / CPY / BIT
    case 0xE0:
      cmp(x, fetch());
      break;
    case 0xE4:
      cmp(x, rd(fetch()));
      n = 3;
      break;
    case 0xEC:
      cmp(x, rd(fetch16()));
      n = 4;
      break;
    case 0xC0:
      cmp(y, fetch());
      break;
    case 0xC4:
      cmp(y, rd(fetch()));
      n = 3;
      break;
    case 0xCC:
      cmp(y, rd(fetch16()));
      n = 4;
      break;
    case 0x24:
      bitTest(rd(fetch()));
      n = 3;
      break;
    case 0x2C:
      bitTest(rd(fetch16()));
      n = 4;
      break;

    // Branches
    case 0x10:
      n = branch(!(p & N));
      break;
    case 0x30:
      n = branch((p & N) != 0);
      break;
    case 0x50:
      n = branch(!(p & V));
      break;
    case 0x70:
      n = branch((p & V) != 0);
      break;
    case 0x90:
      n = branch(!(p & C));
      break;
    case 0xB0:
      n = branch((p & C) != 0);
      break;
    case 0xD0:
      n = branch(!(p & Z));
      break;
    case 0xF0:
      n = branch((p & Z) != 0);
      break;

    // Jumps and returns
    case 0x4C:
      pc = fetch16();
      n = 3;
      break;
    case 0x6C: {
      // The NMOS bug: the high byte is fetched from the same page, so
      // JMP ($12FF) reads $12FF and $1200.
      const uint16_t ptr = fetch16();
      const uint16_t hiAddr = static_cast<uint16_t>((ptr & 0xFF00) | ((ptr + 1) & 0x00FF));
      pc = static_cast<uint16_t>(rd(ptr) | (rd(hiAddr) << 8));
      n = 5;
      break;
    }
    case 0x20: {
      const uint16_t target = fetch16();
      const uint16_t ret = static_cast<uint16_t>(pc - 1);
      push(static_cast<uint8_t>(ret >> 8));
      push(static_cast<uint8_t>(ret & 0xFF));
      pc = target;
      n = 6;
      break;
    }
    case 0x60: {
      const uint16_t lo = pull();
      pc = static_cast<uint16_t>((lo | (pull() << 8)) + 1);
      n = 6;
      break;
    }
    case 0x40: {
      p = static_cast<uint8_t>((pull() & ~B) | U);
      const uint16_t lo = pull();
      pc = static_cast<uint16_t>(lo | (pull() << 8));
      n = 6;
      break;
    }
    case 0x00:
      // BRK skips its padding byte: the return address is two past the opcode.
      ++pc;
      interrupt(0xFFFE, true);
      n = 7;
      break;

    // Flags
    case 0x18:
      setFlag(C, false);
      break;
    case 0x38:
      setFlag(C, true);
      break;
    case 0x58:
      setFlag(I, false);
      break;
    case 0x78:
      setFlag(I, true);
      break;
    case 0xB8:
      setFlag(V, false);
      break;
    case 0xD8:
      setFlag(D, false);
      break;
    case 0xF8:
      setFlag(D, true);
      break;

    // Transfers, increments, stack
    case 0xAA:
      x = a;
      setZN(x);
      break;
    case 0xA8:
      y = a;
      setZN(y);
      break;
    case 0x8A:
      a = x;
      setZN(a);
      break;
    case 0x98:
      a = y;
      setZN(a);
      break;
    case 0xBA:
      x = sp;
      setZN(x);
      break;
    case 0x9A:
      sp = x;
      break;
    case 0xE8:
      ++x;
      setZN(x);
      break;
    case 0xC8:
      ++y;
      setZN(y);
      break;
    case 0xCA:
      --x;
      setZN(x);
      break;
    case 0x88:
      --y;
      setZN(y);
      break;
    case 0x48:
      push(a);
      n = 3;
      break;
    case 0x68:
      a = pull();
      setZN(a);
      n = 4;
      break;
    case 0x08:
      push(static_cast<uint8_t>(p | B | U));
      n = 3;
      break;
    case 0x28:
      p = static_cast<uint8_t>((pull() & ~B) | U);
      n = 4;
      break;
    case 0xEA:
      break;

    // Undocumented: LAX and SAX, which a few Apple II programs rely on.
    case 0xA7:
      a = x = rd(fetch());
      setZN(a);
      n = 3;
      break;
    case 0xB7:
      a = x = rd(zpY());
      setZN(a);
      n = 4;
      break;
    case 0xAF:
      a = x = rd(fetch16());
      setZN(a);
      n = 4;
      break;
    case 0xBF: {
      int e = 0;
      a = x = rd(absIdx(y, e));
      setZN(a);
      n = 4 + e;
      break;
    }
    case 0xA3:
      a = x = rd(indX());
      setZN(a);
      n = 6;
      break;
    case 0xB3: {
      int e = 0;
      a = x = rd(indY(e));
      setZN(a);
      n = 5 + e;
      break;
    }
    case 0x87:
      wr(fetch(), static_cast<uint8_t>(a & x));
      n = 3;
      break;
    case 0x97:
      wr(zpY(), static_cast<uint8_t>(a & x));
      n = 4;
      break;
    case 0x8F:
      wr(fetch16(), static_cast<uint8_t>(a & x));
      n = 4;
      break;
    case 0x83:
      wr(indX(), static_cast<uint8_t>(a & x));
      n = 6;
      break;

    // Undocumented NOPs, by length, so the program counter stays in step.
    case 0x80:
    case 0x82:
    case 0x89:
    case 0xC2:
    case 0xE2:
      ++pc;
      break;
    case 0x04:
    case 0x44:
    case 0x64:
      ++pc;
      n = 3;
      break;
    case 0x14:
    case 0x34:
    case 0x54:
    case 0x74:
    case 0xD4:
    case 0xF4:
      ++pc;
      n = 4;
      break;
    case 0x0C:
      pc = static_cast<uint16_t>(pc + 2);
      n = 4;
      break;
    case 0x1C:
    case 0x3C:
    case 0x5C:
    case 0x7C:
    case 0xDC:
    case 0xFC: {
      int e = 0;
      (void)absIdx(x, e);
      n = 4 + e;
      break;
    }
    default:
      // Every other undocumented opcode is treated as a one-byte NOP. The
      // real part does something odd or locks up; neither helps anyone here.
      break;
  }
  cycles += static_cast<uint64_t>(n);
  return n;
}

#undef A2_GROUP1
#undef A2_RMW

}  // namespace apple2

// SPDX-License-Identifier: MIT
#include "cpu6502.h"

namespace rr {

void Cpu6502::reset() {
    a = x = y = 0;
    sp = 0xFD;
    p = U | I;
    jammed = false;
    const uint8_t lo = rd(0xFFFC);
    const uint8_t hi = rd(0xFFFD);
    pc = uint16_t(lo | (hi << 8));
}

uint16_t Cpu6502::amZPI(uint8_t idx) {
    const uint8_t z = fetch();
    rd(z);  // dummy read while adding index
    return uint8_t(z + idx);
}

uint16_t Cpu6502::amABS() {
    const uint8_t lo = fetch();
    const uint8_t hi = fetch();
    return uint16_t(lo | (hi << 8));
}

uint16_t Cpu6502::amABI(uint8_t idx, bool write) {
    const uint16_t base = amABS();
    const uint16_t addr = uint16_t(base + idx);
    if (write || ((base ^ addr) & 0xFF00))
        rd(uint16_t((base & 0xFF00) | (addr & 0x00FF)));
    return addr;
}

uint16_t Cpu6502::amIZX() {
    const uint8_t z = fetch();
    rd(z);
    const uint8_t ptr = uint8_t(z + x);
    const uint8_t lo = rd(ptr);
    const uint8_t hi = rd(uint8_t(ptr + 1));
    return uint16_t(lo | (hi << 8));
}

uint16_t Cpu6502::amIZY(bool write) {
    const uint8_t z = fetch();
    const uint8_t lo = rd(z);
    const uint8_t hi = rd(uint8_t(z + 1));
    const uint16_t base = uint16_t(lo | (hi << 8));
    const uint16_t addr = uint16_t(base + y);
    if (write || ((base ^ addr) & 0xFF00))
        rd(uint16_t((base & 0xFF00) | (addr & 0x00FF)));
    return addr;
}

void Cpu6502::branch(bool cond) {
    const int8_t off = int8_t(fetch());
    if (!cond) return;
    rd(pc);
    const uint16_t target = uint16_t(pc + off);
    if ((target ^ pc) & 0xFF00) rd(uint16_t((pc & 0xFF00) | (target & 0x00FF)));
    pc = target;
}

void Cpu6502::adc(uint8_t v) {
    const unsigned c = p & C;
    if (p & D) {
        unsigned lo = (a & 0x0F) + (v & 0x0F) + c;
        unsigned hi = (a & 0xF0) + (v & 0xF0);
        if (lo > 9) { lo += 6; }
        if (lo > 0x0F) hi += 0x10;
        const uint8_t bin = uint8_t(a + v + c);
        setFlag(Z, bin == 0);
        setFlag(N, hi & 0x80);
        setFlag(V, (~(a ^ v) & (a ^ hi) & 0x80) != 0);
        if (hi > 0x90) hi += 0x60;
        setFlag(C, hi > 0xFF);
        a = uint8_t((lo & 0x0F) | (hi & 0xF0));
    } else {
        const unsigned sum = a + v + c;
        setFlag(C, sum > 0xFF);
        setFlag(V, (~(a ^ v) & (a ^ sum) & 0x80) != 0);
        a = uint8_t(sum);
        setZN(a);
    }
}

void Cpu6502::sbc(uint8_t v) {
    const unsigned borrow = (p & C) ? 0 : 1;
    const unsigned diff = unsigned(a) - v - borrow;
    if (p & D) {
        int lo = int(a & 0x0F) - int(v & 0x0F) - int(borrow);
        int hi = int(a & 0xF0) - int(v & 0xF0);
        if (lo < 0) { lo -= 6; hi -= 0x10; }
        if (hi < 0) hi -= 0x60;
        setFlag(V, ((a ^ v) & (a ^ diff) & 0x80) != 0);
        setFlag(C, diff < 0x100);
        setZN(uint8_t(diff));
        a = uint8_t((lo & 0x0F) | (hi & 0xF0));
    } else {
        setFlag(C, diff < 0x100);
        setFlag(V, ((a ^ v) & (a ^ diff) & 0x80) != 0);
        a = uint8_t(diff);
        setZN(a);
    }
}

void Cpu6502::cmp(uint8_t r, uint8_t v) {
    setFlag(C, r >= v);
    setZN(uint8_t(r - v));
}

uint8_t Cpu6502::asl(uint8_t v) { setFlag(C, v & 0x80); v <<= 1; setZN(v); return v; }
uint8_t Cpu6502::lsr(uint8_t v) { setFlag(C, v & 0x01); v >>= 1; setZN(v); return v; }
uint8_t Cpu6502::rol(uint8_t v) { const uint8_t c = p & C; setFlag(C, v & 0x80); v = uint8_t((v << 1) | c); setZN(v); return v; }
uint8_t Cpu6502::ror(uint8_t v) { const uint8_t c = p & C; setFlag(C, v & 0x01); v = uint8_t((v >> 1) | (c << 7)); setZN(v); return v; }

bool Cpu6502::step() {
    if (jammed) { rd(pc); return false; }
    ++instructions;
    const uint8_t op = fetch();

    // Operand access patterns ------------------------------------------------
    // Each macro computes `ad` (effective address) with the correct cycles.
#define RD_IMM  const uint16_t ad = pc++
#define RD_ZP   const uint16_t ad = amZP()
#define RD_ZPX  const uint16_t ad = amZPI(x)
#define RD_ZPY  const uint16_t ad = amZPI(y)
#define RD_ABS  const uint16_t ad = amABS()
#define RD_ABX  const uint16_t ad = amABI(x, false)
#define RD_ABY  const uint16_t ad = amABI(y, false)
#define RD_IZX  const uint16_t ad = amIZX()
#define RD_IZY  const uint16_t ad = amIZY(false)
#define WR_ABX  const uint16_t ad = amABI(x, true)
#define WR_ABY  const uint16_t ad = amABI(y, true)
#define WR_IZY  const uint16_t ad = amIZY(true)
#define IMPLIED rd(pc)
#define RMW(expr) { uint8_t v = rd(ad); wr(ad, v); v = expr; wr(ad, v); }

    switch (op) {
    // ---- loads ----
    case 0xA9: { RD_IMM; a = rd(ad); setZN(a); break; }
    case 0xA5: { RD_ZP;  a = rd(ad); setZN(a); break; }
    case 0xB5: { RD_ZPX; a = rd(ad); setZN(a); break; }
    case 0xAD: { RD_ABS; a = rd(ad); setZN(a); break; }
    case 0xBD: { RD_ABX; a = rd(ad); setZN(a); break; }
    case 0xB9: { RD_ABY; a = rd(ad); setZN(a); break; }
    case 0xA1: { RD_IZX; a = rd(ad); setZN(a); break; }
    case 0xB1: { RD_IZY; a = rd(ad); setZN(a); break; }
    case 0xA2: { RD_IMM; x = rd(ad); setZN(x); break; }
    case 0xA6: { RD_ZP;  x = rd(ad); setZN(x); break; }
    case 0xB6: { RD_ZPY; x = rd(ad); setZN(x); break; }
    case 0xAE: { RD_ABS; x = rd(ad); setZN(x); break; }
    case 0xBE: { RD_ABY; x = rd(ad); setZN(x); break; }
    case 0xA0: { RD_IMM; y = rd(ad); setZN(y); break; }
    case 0xA4: { RD_ZP;  y = rd(ad); setZN(y); break; }
    case 0xB4: { RD_ZPX; y = rd(ad); setZN(y); break; }
    case 0xAC: { RD_ABS; y = rd(ad); setZN(y); break; }
    case 0xBC: { RD_ABX; y = rd(ad); setZN(y); break; }
    // ---- stores ----
    case 0x85: { RD_ZP;  wr(ad, a); break; }
    case 0x95: { RD_ZPX; wr(ad, a); break; }
    case 0x8D: { RD_ABS; wr(ad, a); break; }
    case 0x9D: { WR_ABX; wr(ad, a); break; }
    case 0x99: { WR_ABY; wr(ad, a); break; }
    case 0x81: { RD_IZX; wr(ad, a); break; }
    case 0x91: { WR_IZY; wr(ad, a); break; }
    case 0x86: { RD_ZP;  wr(ad, x); break; }
    case 0x96: { RD_ZPY; wr(ad, x); break; }
    case 0x8E: { RD_ABS; wr(ad, x); break; }
    case 0x84: { RD_ZP;  wr(ad, y); break; }
    case 0x94: { RD_ZPX; wr(ad, y); break; }
    case 0x8C: { RD_ABS; wr(ad, y); break; }
    // ---- transfers ----
    case 0xAA: IMPLIED; x = a; setZN(x); break;
    case 0xA8: IMPLIED; y = a; setZN(y); break;
    case 0x8A: IMPLIED; a = x; setZN(a); break;
    case 0x98: IMPLIED; a = y; setZN(a); break;
    case 0xBA: IMPLIED; x = sp; setZN(x); break;
    case 0x9A: IMPLIED; sp = x; break;
    // ---- stack ----
    case 0x48: IMPLIED; push(a); break;
    case 0x08: IMPLIED; push(p | B | U); break;
    case 0x68: IMPLIED; rd(0x0100 | sp); a = pull(); setZN(a); break;
    case 0x28: IMPLIED; rd(0x0100 | sp); p = (pull() & ~B) | U; break;
    // ---- logic / arithmetic ----
#define ALU_GROUP(base, OPEXPR) \
    case base + 0x09: { RD_IMM; uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x05: { RD_ZP;  uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x15: { RD_ZPX; uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x0D: { RD_ABS; uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x1D: { RD_ABX; uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x19: { RD_ABY; uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x01: { RD_IZX; uint8_t v = rd(ad); OPEXPR; break; } \
    case base + 0x11: { RD_IZY; uint8_t v = rd(ad); OPEXPR; break; }
    ALU_GROUP(0x00, a |= v; setZN(a))
    ALU_GROUP(0x20, a &= v; setZN(a))
    ALU_GROUP(0x40, a ^= v; setZN(a))
    ALU_GROUP(0x60, adc(v))
    ALU_GROUP(0xC0, cmp(a, v))
    ALU_GROUP(0xE0, sbc(v))
#undef ALU_GROUP
    case 0xEB: { RD_IMM; sbc(rd(ad)); break; }  // illegal SBC imm
    case 0xE0: { RD_IMM; cmp(x, rd(ad)); break; }
    case 0xE4: { RD_ZP;  cmp(x, rd(ad)); break; }
    case 0xEC: { RD_ABS; cmp(x, rd(ad)); break; }
    case 0xC0: { RD_IMM; cmp(y, rd(ad)); break; }
    case 0xC4: { RD_ZP;  cmp(y, rd(ad)); break; }
    case 0xCC: { RD_ABS; cmp(y, rd(ad)); break; }
    case 0x24: { RD_ZP;  uint8_t v = rd(ad); setFlag(Z, !(a & v)); p = (p & 0x3F) | (v & 0xC0); break; }
    case 0x2C: { RD_ABS; uint8_t v = rd(ad); setFlag(Z, !(a & v)); p = (p & 0x3F) | (v & 0xC0); break; }
    // ---- shifts / inc / dec ----
#define RMW_GROUP(base, FN) \
    case base + 0x06: { RD_ZP;  RMW(FN(v)); break; } \
    case base + 0x16: { RD_ZPX; RMW(FN(v)); break; } \
    case base + 0x0E: { RD_ABS; RMW(FN(v)); break; } \
    case base + 0x1E: { WR_ABX; RMW(FN(v)); break; }
    RMW_GROUP(0x00, asl)
    RMW_GROUP(0x20, rol)
    RMW_GROUP(0x40, lsr)
    RMW_GROUP(0x60, ror)
#undef RMW_GROUP
    case 0x0A: IMPLIED; a = asl(a); break;
    case 0x2A: IMPLIED; a = rol(a); break;
    case 0x4A: IMPLIED; a = lsr(a); break;
    case 0x6A: IMPLIED; a = ror(a); break;
#define INCDEC(expr) [&](uint8_t v) { v = uint8_t(expr); setZN(v); return v; }(v)
    case 0xE6: { RD_ZP;  RMW(INCDEC(v + 1)); break; }
    case 0xF6: { RD_ZPX; RMW(INCDEC(v + 1)); break; }
    case 0xEE: { RD_ABS; RMW(INCDEC(v + 1)); break; }
    case 0xFE: { WR_ABX; RMW(INCDEC(v + 1)); break; }
    case 0xC6: { RD_ZP;  RMW(INCDEC(v - 1)); break; }
    case 0xD6: { RD_ZPX; RMW(INCDEC(v - 1)); break; }
    case 0xCE: { RD_ABS; RMW(INCDEC(v - 1)); break; }
    case 0xDE: { WR_ABX; RMW(INCDEC(v - 1)); break; }
    case 0xE8: IMPLIED; ++x; setZN(x); break;
    case 0xC8: IMPLIED; ++y; setZN(y); break;
    case 0xCA: IMPLIED; --x; setZN(x); break;
    case 0x88: IMPLIED; --y; setZN(y); break;
    // ---- flags ----
    case 0x18: IMPLIED; p &= ~C; break;
    case 0x38: IMPLIED; p |= C; break;
    case 0x58: IMPLIED; p &= ~I; break;
    case 0x78: IMPLIED; p |= I; break;
    case 0xB8: IMPLIED; p &= ~V; break;
    case 0xD8: IMPLIED; p &= ~D; break;
    case 0xF8: IMPLIED; p |= D; break;
    // ---- branches ----
    case 0x10: branch(!(p & N)); break;
    case 0x30: branch(p & N); break;
    case 0x50: branch(!(p & V)); break;
    case 0x70: branch(p & V); break;
    case 0x90: branch(!(p & C)); break;
    case 0xB0: branch(p & C); break;
    case 0xD0: branch(!(p & Z)); break;
    case 0xF0: branch(p & Z); break;
    // ---- jumps ----
    case 0x4C: pc = amABS(); break;
    case 0x6C: {
        const uint16_t ptr = amABS();
        const uint8_t lo = rd(ptr);
        const uint8_t hi = rd(uint16_t((ptr & 0xFF00) | uint8_t(ptr + 1)));  // page-wrap bug
        pc = uint16_t(lo | (hi << 8));
        break;
    }
    case 0x20: {
        const uint8_t lo = fetch();
        rd(0x0100 | sp);
        push(uint8_t(pc >> 8));
        push(uint8_t(pc));
        const uint8_t hi = rd(pc);
        pc = uint16_t(lo | (hi << 8));
        break;
    }
    case 0x60: {
        IMPLIED; rd(0x0100 | sp);
        const uint8_t lo = pull();
        const uint8_t hi = pull();
        pc = uint16_t(lo | (hi << 8));
        rd(pc); ++pc;
        break;
    }
    case 0x40: {
        IMPLIED; rd(0x0100 | sp);
        p = (pull() & ~B) | U;
        const uint8_t lo = pull();
        const uint8_t hi = pull();
        pc = uint16_t(lo | (hi << 8));
        break;
    }
    case 0x00: {  // BRK
        fetch();
        push(uint8_t(pc >> 8));
        push(uint8_t(pc));
        push(p | B | U);
        p |= I;
        const uint8_t lo = rd(0xFFFE);
        const uint8_t hi = rd(0xFFFF);
        pc = uint16_t(lo | (hi << 8));
        break;
    }
    // ---- NOPs (official + common illegal) ----
    case 0xEA: case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA: IMPLIED; break;
    case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2: { RD_IMM; rd(ad); break; }
    case 0x04: case 0x44: case 0x64: { RD_ZP; rd(ad); break; }
    case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4: { RD_ZPX; rd(ad); break; }
    case 0x0C: { RD_ABS; rd(ad); break; }
    case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC: { RD_ABX; rd(ad); break; }
    // ---- common illegal opcodes used by some 2600 games ----
    case 0xA7: { RD_ZP;  a = x = rd(ad); setZN(a); break; }  // LAX
    case 0xB7: { RD_ZPY; a = x = rd(ad); setZN(a); break; }
    case 0xAF: { RD_ABS; a = x = rd(ad); setZN(a); break; }
    case 0xBF: { RD_ABY; a = x = rd(ad); setZN(a); break; }
    case 0xA3: { RD_IZX; a = x = rd(ad); setZN(a); break; }
    case 0xB3: { RD_IZY; a = x = rd(ad); setZN(a); break; }
    case 0x87: { RD_ZP;  wr(ad, a & x); break; }  // SAX
    case 0x97: { RD_ZPY; wr(ad, a & x); break; }
    case 0x8F: { RD_ABS; wr(ad, a & x); break; }
    case 0x83: { RD_IZX; wr(ad, a & x); break; }
#define ILL_RMW(base, BODY) \
    case base + 0x07: { RD_ZP;  RMW(BODY); break; } \
    case base + 0x17: { RD_ZPX; RMW(BODY); break; } \
    case base + 0x0F: { RD_ABS; RMW(BODY); break; } \
    case base + 0x1F: { WR_ABX; RMW(BODY); break; } \
    case base + 0x1B: { WR_ABY; RMW(BODY); break; } \
    case base + 0x03: { RD_IZX; RMW(BODY); break; } \
    case base + 0x13: { WR_IZY; RMW(BODY); break; }
    ILL_RMW(0x00, [&](uint8_t t) { t = asl(t); a |= t; setZN(a); return t; }(v))             // SLO
    ILL_RMW(0x20, [&](uint8_t t) { t = rol(t); a &= t; setZN(a); return t; }(v))             // RLA
    ILL_RMW(0x40, [&](uint8_t t) { t = lsr(t); a ^= t; setZN(a); return t; }(v))             // SRE
    ILL_RMW(0x60, [&](uint8_t t) { t = ror(t); adc(t); return t; }(v))                       // RRA
    ILL_RMW(0xC0, [&](uint8_t t) { t = uint8_t(t - 1); cmp(a, t); return t; }(v))            // DCP
    ILL_RMW(0xE0, [&](uint8_t t) { t = uint8_t(t + 1); sbc(t); return t; }(v))               // ISB
#undef ILL_RMW
    case 0x0B: case 0x2B: { RD_IMM; a &= rd(ad); setZN(a); setFlag(C, a & 0x80); break; }  // ANC
    case 0x4B: { RD_IMM; a &= rd(ad); a = lsr(a); break; }                                 // ALR
    case 0xCB: { RD_IMM; uint8_t v = rd(ad); unsigned t = unsigned(a & x) - v; x = uint8_t(t); setFlag(C, t < 0x100); setZN(x); break; }  // SBX
    // ---- jam ----
    case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52:
    case 0x62: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
        jammed = true; --pc; return false;
    default:
        // Remaining unstable illegal opcodes: treat as 2-cycle NOP.
        IMPLIED;
        break;
    }
#undef RD_IMM
#undef RD_ZP
#undef RD_ZPX
#undef RD_ZPY
#undef RD_ABS
#undef RD_ABX
#undef RD_ABY
#undef RD_IZX
#undef RD_IZY
#undef WR_ABX
#undef WR_ABY
#undef WR_IZY
#undef IMPLIED
#undef RMW
#undef INCDEC
    return true;
}

} // namespace rr

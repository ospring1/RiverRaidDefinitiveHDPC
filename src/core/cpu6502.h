// MOS 6502/6507 CPU core, cycle-accurate at bus-access granularity.
// Every bus access (including dummy reads/writes) is exactly one CPU cycle,
// so the bus implementation can advance the rest of the machine on each access.
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace rr {

class Bus {
public:
    virtual ~Bus() = default;
    virtual uint8_t read(uint16_t addr) = 0;
    virtual void write(uint16_t addr, uint8_t value) = 0;
};

class Cpu6502 {
public:
    enum Flag : uint8_t { C = 0x01, Z = 0x02, I = 0x04, D = 0x08, B = 0x10, U = 0x20, V = 0x40, N = 0x80 };

    explicit Cpu6502(Bus& bus) : bus_(bus) {}

    void reset();
    // Executes one full instruction. Returns false if a jammed (KIL) opcode was hit.
    bool step();

    uint16_t pc = 0;
    uint8_t a = 0, x = 0, y = 0, sp = 0xFD, p = U | I;
    uint64_t instructions = 0;
    bool jammed = false;

private:
    uint8_t rd(uint16_t addr) { return bus_.read(addr); }
    void wr(uint16_t addr, uint8_t v) { bus_.write(addr, v); }
    uint8_t fetch() { return rd(pc++); }
    void push(uint8_t v) { wr(0x0100 | sp, v); --sp; }
    uint8_t pull() { ++sp; return rd(0x0100 | sp); }
    void setZN(uint8_t v) { p = (p & ~(Z | N)) | (v ? 0 : Z) | (v & N); }
    void setFlag(uint8_t f, bool on) { p = on ? (p | f) : (p & ~f); }

    // Addressing helpers: return the effective address. `write` forces the
    // indexed dummy read that stores/RMW instructions always perform.
    uint16_t amZP() { return fetch(); }
    uint16_t amZPI(uint8_t idx);
    uint16_t amABS();
    uint16_t amABI(uint8_t idx, bool write);
    uint16_t amIZX();
    uint16_t amIZY(bool write);

    void branch(bool cond);
    void adc(uint8_t v);
    void sbc(uint8_t v);
    void cmp(uint8_t r, uint8_t v);
    uint8_t asl(uint8_t v);
    uint8_t lsr(uint8_t v);
    uint8_t rol(uint8_t v);
    uint8_t ror(uint8_t v);

    Bus& bus_;
};

} // namespace rr

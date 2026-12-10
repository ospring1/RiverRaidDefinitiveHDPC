// SPDX-License-Identifier: MIT
#include "atari2600.h"

#include <cstring>
#include <type_traits>

namespace rr {

namespace {
constexpr uint32_t kStateMagic = 0x53523252;  // "R2RS"
constexpr uint32_t kStateVersion = 1;

struct Writer {
    std::vector<uint8_t>& out;
    template <class T> void operator()(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const uint8_t*>(&v);
        out.insert(out.end(), p, p + sizeof(T));
    }
};
struct Reader {
    const std::vector<uint8_t>& in;
    size_t pos = 0;
    bool ok = true;
    template <class T> void operator()(T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (pos + sizeof(T) > in.size()) { ok = false; return; }
        std::memcpy(&v, in.data() + pos, sizeof(T));
        pos += sizeof(T);
    }
};
} // namespace

Atari2600::Atari2600() : cpu(*this) {}

void Atari2600::loadRom(const std::vector<uint8_t>& rom4k) {
    for (size_t i = 0; i < rom_.size(); ++i) rom_[i] = rom4k[i % rom4k.size()];
}

void Atari2600::powerOn() {
    tia.reset();
    riot.reset();
    cycles = 0;
    cpu.reset();
}

void Atari2600::cycle() {
    tia.tick(); tia.tick(); tia.tick();
    riot.tick();
    ++cycles;
}

void Atari2600::waitSync() {
    // RDY is pulled low by WSYNC: the CPU stalls until the start of the next line.
    // If the WSYNC write completed exactly at the end of a line, the new line
    // has already started and RDY is released immediately.
    while (tia.wsyncHalt) {
        if (tia.hclock == 0) { tia.wsyncHalt = false; break; }
        cycle();
    }
}

uint8_t Atari2600::read(uint16_t addr) {
    waitSync();
    cycle();
    addr &= 0x1FFF;
    uint8_t v;
    if (addr & 0x1000) v = rom_[addr & 0x0FFF];
    else if (!(addr & 0x0080)) v = tia.read(uint8_t(addr), lastBus_);
    else if (!(addr & 0x0200)) v = riot.ram[addr & 0x7F];
    else v = riot.read(addr);
    lastBus_ = v;
    return v;
}

void Atari2600::write(uint16_t addr, uint8_t value) {
    cycle();
    addr &= 0x1FFF;
    lastBus_ = value;
    if (addr & 0x1000) return;  // ROM: no bankswitching on 4K carts
    if (!(addr & 0x0080)) tia.write(uint8_t(addr), value);
    else if (!(addr & 0x0200)) riot.ram[addr & 0x7F] = value;
    else riot.write(addr, value);
}

bool Atari2600::runFrame() {
    tia.frameReady = false;
    const uint64_t limit = cycles + 76ull * 400;  // safety bound
    while (!tia.frameReady && cycles < limit) {
        if (!hooks_.empty()) {
            auto it = hooks_.find(cpu.pc & 0x0FFF);
            if (it != hooks_.end() && (cpu.pc & 0x1000))
                for (auto& h : it->second) h(*this);
        }
        if (!cpu.step()) return false;
        if (lineTagZp_) tia.tagLine(riot.ram[lineTagZp_ & 0x7F]);
    }
    return true;
}

std::vector<uint8_t> Atari2600::saveState() const {
    std::vector<uint8_t> out;
    Writer w{out};
    w(kStateMagic); w(kStateVersion);
    w(cpu.pc); w(cpu.a); w(cpu.x); w(cpu.y); w(cpu.sp); w(cpu.p); w(cpu.jammed);
    w(riot.ram); w(riot.intim); w(riot.interval); w(riot.subCounter); w(riot.timerFlag);
    w(riot.swacnt); w(riot.swbcnt);
    w(cycles); w(lastBus_);
    const_cast<Tia&>(tia).visitState(w);
    return out;
}

bool Atari2600::loadState(const std::vector<uint8_t>& blob) {
    Reader r{blob};
    uint32_t magic = 0, version = 0;
    r(magic); r(version);
    if (!r.ok || magic != kStateMagic || version != kStateVersion) return false;
    r(cpu.pc); r(cpu.a); r(cpu.x); r(cpu.y); r(cpu.sp); r(cpu.p); r(cpu.jammed);
    r(riot.ram); r(riot.intim); r(riot.interval); r(riot.subCounter); r(riot.timerFlag);
    r(riot.swacnt); r(riot.swbcnt);
    r(cycles); r(lastBus_);
    tia.visitState(r);
    tia.audioOut.clear();
    return r.ok;
}

} // namespace rr

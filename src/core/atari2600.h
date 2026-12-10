// Atari 2600 machine: 6507 + TIA + RIOT + 4K cartridge, with PC hooks used by
// the enhancement/co-op layer (the ROM itself is never modified on disk).
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "cpu6502.h"
#include "riot.h"
#include "tia.h"

namespace rr {

class Atari2600 final : public Bus {
public:
    Atari2600();

    void loadRom(const std::vector<uint8_t>& rom4k);
    void powerOn();
    // Runs until the TIA completes a frame (VSYNC). Returns false if the CPU jammed.
    bool runFrame();

    uint8_t read(uint16_t addr) override;
    void write(uint16_t addr, uint8_t value) override;

    // Hooks run *before* the instruction at the given ROM address executes.
    using Hook = std::function<void(Atari2600&)>;
    void addHook(uint16_t romAddr, Hook h) { hooks_[romAddr & 0x0FFF].push_back(std::move(h)); }
    void clearHooks() { hooks_.clear(); }
    // Samples RAM[zp] into Tia::frameLineTag for every scanline (0 = off).
    void setLineTagAddress(uint8_t zp) { lineTagZp_ = zp; }

    // Direct RAM helpers (addresses $80..$FF).
    uint8_t ram(uint8_t zp) const { return riot.ram[zp & 0x7F]; }
    void setRam(uint8_t zp, uint8_t v) { riot.ram[zp & 0x7F] = v; }
    const std::array<uint8_t, 4096>& rom() const { return rom_; }

    // Save states (binary blob, versioned).
    std::vector<uint8_t> saveState() const;
    bool loadState(const std::vector<uint8_t>& blob);

    Cpu6502 cpu;
    Tia tia;
    Riot riot;
    uint64_t cycles = 0;

private:
    void cycle();
    void waitSync();

    std::array<uint8_t, 4096> rom_{};
    uint8_t lastBus_ = 0;
    uint8_t lineTagZp_ = 0;
    std::unordered_map<uint16_t, std::vector<Hook>> hooks_;
};

} // namespace rr

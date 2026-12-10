// RIOT (6532): 128 bytes RAM, interval timer, joystick/console switch ports.
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>

namespace rr {

struct Riot {
    std::array<uint8_t, 128> ram{};
    uint8_t intim = 0;
    int interval = 1024;
    int subCounter = 1024;
    bool timerFlag = false;
    uint8_t swacnt = 0, swbcnt = 0;

    // Inputs (active-low bits, as on hardware). Set by the frontend.
    uint8_t swcha = 0xFF;  // P0: bits 7..4 = R L D U, P1: bits 3..0
    uint8_t swchb = 0x0B;  // bit0 RESET, bit1 SELECT, bit3 COLOR, bit6/7 difficulty

    void reset() { *this = Riot{}; }

    void tick() {  // once per CPU cycle
        if (--subCounter > 0) return;
        if (intim == 0) {
            timerFlag = true;
            interval = 1;
        }
        --intim;
        subCounter = interval;
    }

    uint8_t read(uint16_t addr) {
        if (addr & 0x04) {
            if (addr & 0x01) {
                const uint8_t v = timerFlag ? 0xC0 : 0x00;
                timerFlag = false;
                return v;
            }
            return intim;
        }
        switch (addr & 0x03) {
        case 0: return swcha;
        case 1: return swacnt;
        case 2: return swchb;
        default: return swbcnt;
        }
    }

    void write(uint16_t addr, uint8_t v) {
        if ((addr & 0x14) == 0x14) {
            static constexpr int kIntervals[4] = {1, 8, 64, 1024};
            interval = kIntervals[addr & 0x03];
            intim = v;
            subCounter = interval;
            timerFlag = false;
            return;
        }
        if (!(addr & 0x04)) {
            if ((addr & 0x03) == 1) swacnt = v;
            if ((addr & 0x03) == 3) swbcnt = v;
        }
    }
};

} // namespace rr

// TIA (Television Interface Adaptor) - video, collisions, input latches and audio.
// Stepped one color clock at a time (228 clocks/scanline, 68 of them HBLANK).
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace rr {

// Per-pixel layer bits written alongside the color index. Used by the
// enhancement / co-op layer to do software collision against the ROM's world.
enum Layer : uint8_t {
    L_PF = 0x01, L_BL = 0x02, L_P0 = 0x04, L_P1 = 0x08, L_M0 = 0x10, L_M1 = 0x20, L_BLANK = 0x80,
};

struct TiaAudioChannel {
    uint8_t audc = 0, audf = 0, audv = 0;
    uint8_t divCounter = 0, div3 = 0, div31 = 0;
    uint16_t poly4 = 0x0F, poly5 = 0x1F, poly9 = 0x1FF;
    bool out = false;
    void clock();
    int level() const { return out ? audv : 0; }
};

class Tia {
public:
    static constexpr int kWidth = 160;
    static constexpr int kMaxLines = 320;
    static constexpr int kClocksPerLine = 228;
    static constexpr int kHBlank = 68;

    void reset();
    void tick();                       // advance one color clock
    void write(uint8_t reg, uint8_t v);
    uint8_t read(uint8_t reg, uint8_t busNoise) const;

    // CPU RDY line (set by WSYNC write, released at start of next line).
    bool wsyncHalt = false;

    int hclock = 0;
    int scanline = 0;

    // Completed frame (palette index in bits 1..7, i.e. raw COLUxx & 0xFE).
    std::array<uint8_t, kWidth * kMaxLines> frameColor{};
    std::array<uint8_t, kWidth * kMaxLines> frameLayers{};
    int frameLines = 0;
    // Per-scanline tag (a RAM byte sampled by the machine while the line is
    // drawn, e.g. the ROM's kernel block counter). 0xFF = not sampled.
    std::array<uint8_t, kMaxLines> frameLineTag{};
    void tagLine(uint8_t v) { if (scanline < kMaxLines) lineTag_[scanline] = v; }
    bool frameReady = false;
    uint64_t frameCount = 0;

    // Input (set by the machine/frontend). true = pressed.
    bool fire[2] = {false, false};

    // Audio samples (one per half-scanline, ~31.4 kHz), mono 0..30 range.
    std::vector<uint8_t> audioOut;
    TiaAudioChannel ch[2];

    // Visits every piece of emulated state (for save states / rewind / netplay).
    template <class F> void visitState(F&& f) {
        f(wsyncHalt); f(hclock); f(scanline); f(ch[0]); f(ch[1]);
        f(color_); f(layers_); f(vsync_); f(vblank_); f(nusiz_); f(colup_); f(colupf_); f(colubk_);
        f(ctrlpf_); f(refp_); f(pf0_); f(pf1_); f(pf2_); f(grpNew_); f(grpOld_); f(enam_);
        f(enablNew_); f(enablOld_); f(hmp_); f(hmm_); f(hmbl_); f(vdelp_); f(vdelbl_); f(resmp_);
        f(posP_); f(posM_); f(posBL_); f(hmoveBlank_); f(collision_); f(latch_);
    }

private:
    void renderPixel(int x);
    void endFrame();
    bool playerPixel(int idx, int x) const;
    bool missilePixel(int idx, int x) const;
    bool ballPixel(int x) const;
    bool pfPixel(int x) const;

    std::array<uint8_t, kWidth * kMaxLines> color_{};
    std::array<uint8_t, kWidth * kMaxLines> layers_{};
    std::array<uint8_t, kMaxLines> lineTag_{};

    uint8_t vsync_ = 0, vblank_ = 0;
    uint8_t nusiz_[2] = {}, colup_[2] = {}, colupf_ = 0, colubk_ = 0, ctrlpf_ = 0;
    uint8_t refp_[2] = {}, pf0_ = 0, pf1_ = 0, pf2_ = 0;
    uint8_t grpNew_[2] = {}, grpOld_[2] = {};
    uint8_t enam_[2] = {}, enablNew_ = 0, enablOld_ = 0;
    int8_t hmp_[2] = {}, hmm_[2] = {}, hmbl_ = 0;
    uint8_t vdelp_[2] = {}, vdelbl_ = 0, resmp_[2] = {};
    int posP_[2] = {}, posM_[2] = {}, posBL_ = 0;
    bool hmoveBlank_ = false;
    uint16_t collision_ = 0;  // 15 collision latches
    bool latch_[2] = {false, false};
};

} // namespace rr

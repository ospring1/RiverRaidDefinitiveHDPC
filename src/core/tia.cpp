// SPDX-License-Identifier: MIT
#include "tia.h"

#include <cstring>

namespace rr {

namespace {
// Collision latch bit indices (pairs map to D7/D6 of read registers 0..7).
enum : int {
    C_M0P1 = 0, C_M0P0, C_M1P0, C_M1P1, C_P0PF, C_P0BL, C_P1PF, C_P1BL,
    C_M0PF, C_M0BL, C_M1PF, C_M1BL, C_BLPF, C_P0P1, C_M0M1,
};

// NUSIZ copy offsets (pixels from the object's position).
constexpr int kCopies[8][4] = {
    {0, -1, -1, -1}, {0, 16, -1, -1}, {0, 32, -1, -1}, {0, 16, 32, -1},
    {0, 64, -1, -1}, {0, -1, -1, -1}, {0, 32, 64, -1}, {0, -1, -1, -1},
};

inline int8_t hmValue(uint8_t v) { return int8_t(v) >> 4; }  // signed high nibble
inline int wrap160(int v) { v %= 160; return v < 0 ? v + 160 : v; }
} // namespace

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------
void TiaAudioChannel::clock() {
    if (divCounter < audf) { ++divCounter; return; }
    divCounter = 0;

    const uint8_t c = audc & 0x0F;
    if (c == 0x00 || c == 0x0B) { out = true; return; }
    if ((c & 0x0C) == 0x0C) {            // modes 12..15 have an extra divide by 3
        if (++div3 < 3) return;
        div3 = 0;
    }

    // advance the shared clock sources
    const bool p5 = poly5 & 1;
    poly5 = uint16_t((poly5 >> 1) | ((((poly5 >> 0) ^ (poly5 >> 2)) & 1) << 4));
    div31 = uint8_t((div31 + 1) % 31);
    const bool d31 = (div31 == 0 || div31 == 18);

    auto stepPoly4 = [&] { poly4 = uint16_t((poly4 >> 1) | ((((poly4 >> 0) ^ (poly4 >> 1)) & 1) << 3)); out = poly4 & 1; };

    switch (c) {
    case 0x01: stepPoly4(); break;
    case 0x02: if (d31) stepPoly4(); break;
    case 0x03: if (p5) stepPoly4(); break;
    case 0x04: case 0x05: case 0x0C: case 0x0D: out = !out; break;
    case 0x06: case 0x0A: case 0x0E: if (d31) out = !out; break;
    case 0x07: case 0x09: case 0x0F: if (p5) out = !out; break;
    case 0x08:
        poly9 = uint16_t((poly9 >> 1) | ((((poly9 >> 0) ^ (poly9 >> 4)) & 1) << 8));
        out = poly9 & 1;
        break;
    default: break;
    }
}

// ---------------------------------------------------------------------------
// Video
// ---------------------------------------------------------------------------
void Tia::reset() {
    *this = Tia{};
    posP_[0] = 3; posP_[1] = 3; posM_[0] = 2; posM_[1] = 2; posBL_ = 2;
}

bool Tia::pfPixel(int x) const {
    int i = x >> 2;  // 0..39
    if (i >= 20) {
        i -= 20;
        if (ctrlpf_ & 0x01) i = 19 - i;
    }
    if (i < 4) return (pf0_ >> (4 + i)) & 1;
    if (i < 12) return (pf1_ >> (7 - (i - 4))) & 1;
    return (pf2_ >> (i - 12)) & 1;
}

bool Tia::playerPixel(int idx, int x) const {
    const uint8_t g = vdelp_[idx] ? grpOld_[idx] : grpNew_[idx];
    if (!g) return false;
    const int mode = nusiz_[idx] & 7;
    const int scale = (mode == 5) ? 2 : (mode == 7) ? 4 : 1;
    const int start = posP_[idx] + (scale > 1 ? 1 : 0);
    const int d = wrap160(x - start);
    for (int c = 0; c < 4; ++c) {
        const int off = kCopies[mode][c];
        if (off < 0) break;
        const int k = d - off;
        if (k >= 0 && k < 8 * scale) {
            const int bit = k / scale;
            return refp_[idx] ? ((g >> bit) & 1) : ((g >> (7 - bit)) & 1);
        }
    }
    return false;
}

bool Tia::missilePixel(int idx, int x) const {
    if (!(enam_[idx] & 0x02) || (resmp_[idx] & 0x02)) return false;
    const int mode = nusiz_[idx] & 7;
    const int size = 1 << ((nusiz_[idx] >> 4) & 3);
    const int d = wrap160(x - posM_[idx]);
    for (int c = 0; c < 4; ++c) {
        const int off = kCopies[mode][c];
        if (off < 0) break;
        const int k = d - off;
        if (k >= 0 && k < size) return true;
    }
    return false;
}

bool Tia::ballPixel(int x) const {
    const uint8_t en = vdelbl_ ? enablOld_ : enablNew_;
    if (!(en & 0x02)) return false;
    const int size = 1 << ((ctrlpf_ >> 4) & 3);
    return wrap160(x - posBL_) < size;
}

void Tia::renderPixel(int x) {
    if (scanline >= kMaxLines) return;
    const int idx = scanline * kWidth + x;
    if ((vblank_ & 0x02) || (hmoveBlank_ && x < 8)) {
        color_[idx] = 0;
        layers_[idx] = L_BLANK;
        return;
    }
    const bool pf = pfPixel(x), bl = ballPixel(x);
    const bool p0 = playerPixel(0, x), p1 = playerPixel(1, x);
    const bool m0 = missilePixel(0, x), m1 = missilePixel(1, x);

    uint16_t c = 0;
    if (m0 && p1) c |= 1u << C_M0P1;
    if (m0 && p0) c |= 1u << C_M0P0;
    if (m1 && p0) c |= 1u << C_M1P0;
    if (m1 && p1) c |= 1u << C_M1P1;
    if (p0 && pf) c |= 1u << C_P0PF;
    if (p0 && bl) c |= 1u << C_P0BL;
    if (p1 && pf) c |= 1u << C_P1PF;
    if (p1 && bl) c |= 1u << C_P1BL;
    if (m0 && pf) c |= 1u << C_M0PF;
    if (m0 && bl) c |= 1u << C_M0BL;
    if (m1 && pf) c |= 1u << C_M1PF;
    if (m1 && bl) c |= 1u << C_M1BL;
    if (bl && pf) c |= 1u << C_BLPF;
    if (p0 && p1) c |= 1u << C_P0P1;
    if (m0 && m1) c |= 1u << C_M0M1;
    collision_ |= c;

    uint8_t pfColor = colupf_;
    if ((ctrlpf_ & 0x02) && !(ctrlpf_ & 0x04)) pfColor = (x < 80) ? colup_[0] : colup_[1];

    uint8_t col = colubk_;
    if (ctrlpf_ & 0x04) {
        if (pf || bl) col = pfColor;
        else if (p0 || m0) col = colup_[0];
        else if (p1 || m1) col = colup_[1];
    } else {
        if (p0 || m0) col = colup_[0];
        else if (p1 || m1) col = colup_[1];
        else if (pf || bl) col = pfColor;
    }
    color_[idx] = col & 0xFE;
    layers_[idx] = uint8_t((pf ? L_PF : 0) | (bl ? L_BL : 0) | (p0 ? L_P0 : 0) | (p1 ? L_P1 : 0) |
                           (m0 ? L_M0 : 0) | (m1 ? L_M1 : 0));
}

void Tia::endFrame() {
    frameLines = scanline < kMaxLines ? scanline : kMaxLines;
    frameColor = color_;
    frameLayers = layers_;
    frameLineTag = lineTag_;
    frameReady = true;
    ++frameCount;
    color_.fill(0);
    layers_.fill(L_BLANK);
    lineTag_.fill(0xFF);
    scanline = 0;
}

void Tia::tick() {
    if (hclock >= kHBlank) renderPixel(hclock - kHBlank);

    // Audio is clocked twice per scanline.
    if (hclock == 9 || hclock == 9 + 114) {
        ch[0].clock();
        ch[1].clock();
        audioOut.push_back(uint8_t(ch[0].level() + ch[1].level()));
    }

    if (++hclock >= kClocksPerLine) {
        hclock = 0;
        hmoveBlank_ = false;
        ++scanline;
        if (scanline > 400) endFrame();  // safety: runaway frame without VSYNC
    }
}

uint8_t Tia::read(uint8_t reg, uint8_t busNoise) const {
    reg &= 0x0F;
    const uint8_t noise = busNoise & 0x3F;
    auto bit = [&](int b) -> uint8_t { return (collision_ >> b) & 1; };
    switch (reg) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05:
        return uint8_t((bit(reg * 2) << 7) | (bit(reg * 2 + 1) << 6) | noise);
    case 0x06: return uint8_t((bit(C_BLPF) << 7) | noise);
    case 0x07: return uint8_t((bit(C_P0P1) << 7) | (bit(C_M0M1) << 6) | noise);
    case 0x08: case 0x09: case 0x0A: case 0x0B:
        return uint8_t(0x00 | noise);  // paddles not connected: grounded
    case 0x0C: case 0x0D: {
        const int p = reg - 0x0C;
        const bool pressed = (vblank_ & 0x40) ? latch_[p] : fire[p];
        return uint8_t((pressed ? 0x00 : 0x80) | noise);
    }
    default: return noise;
    }
}

void Tia::write(uint8_t reg, uint8_t v) {
    const int x = hclock - kHBlank;  // pixel at time of write (negative in HBLANK)
    auto resPos = [&](int delay) { return x < 0 ? delay - 2 : wrap160(x + delay); };
    switch (reg & 0x3F) {
    case 0x00:  // VSYNC
        if ((v & 0x02) && !(vsync_ & 0x02)) endFrame();
        vsync_ = v;
        break;
    case 0x01:
        if (!(vblank_ & 0x40) && (v & 0x40)) { latch_[0] = false; latch_[1] = false; }
        vblank_ = v;
        break;
    case 0x02: wsyncHalt = true; break;
    case 0x03: hclock = 0; break;  // RSYNC (rarely used)
    case 0x04: nusiz_[0] = v; break;
    case 0x05: nusiz_[1] = v; break;
    case 0x06: colup_[0] = v; break;
    case 0x07: colup_[1] = v; break;
    case 0x08: colupf_ = v; break;
    case 0x09: colubk_ = v; break;
    case 0x0A: ctrlpf_ = v; break;
    case 0x0B: refp_[0] = v & 0x08; break;
    case 0x0C: refp_[1] = v & 0x08; break;
    case 0x0D: pf0_ = v; break;
    case 0x0E: pf1_ = v; break;
    case 0x0F: pf2_ = v; break;
    case 0x10: posP_[0] = resPos(5); break;
    case 0x11: posP_[1] = resPos(5); break;
    case 0x12: posM_[0] = resPos(4); break;
    case 0x13: posM_[1] = resPos(4); break;
    case 0x14: posBL_ = resPos(4); break;
    case 0x15: ch[0].audc = v & 0x0F; break;
    case 0x16: ch[1].audc = v & 0x0F; break;
    case 0x17: ch[0].audf = v & 0x1F; break;
    case 0x18: ch[1].audf = v & 0x1F; break;
    case 0x19: ch[0].audv = v & 0x0F; break;
    case 0x1A: ch[1].audv = v & 0x0F; break;
    case 0x1B: grpNew_[0] = v; grpOld_[1] = grpNew_[1]; break;
    case 0x1C: grpNew_[1] = v; grpOld_[0] = grpNew_[0]; enablOld_ = enablNew_; break;
    case 0x1D: enam_[0] = v; break;
    case 0x1E: enam_[1] = v; break;
    case 0x1F: enablNew_ = v; break;
    case 0x20: hmp_[0] = hmValue(v); break;
    case 0x21: hmp_[1] = hmValue(v); break;
    case 0x22: hmm_[0] = hmValue(v); break;
    case 0x23: hmm_[1] = hmValue(v); break;
    case 0x24: hmbl_ = hmValue(v); break;
    case 0x25: vdelp_[0] = v & 1; break;
    case 0x26: vdelp_[1] = v & 1; break;
    case 0x27: vdelbl_ = v & 1; break;
    case 0x28:
        if ((resmp_[0] & 0x02) && !(v & 0x02)) posM_[0] = wrap160(posP_[0] + 3);
        resmp_[0] = v;
        break;
    case 0x29:
        if ((resmp_[1] & 0x02) && !(v & 0x02)) posM_[1] = wrap160(posP_[1] + 3);
        resmp_[1] = v;
        break;
    case 0x2A:  // HMOVE: positive motion values move objects left
        for (int i = 0; i < 2; ++i) {
            posP_[i] = wrap160(posP_[i] - hmp_[i]);
            posM_[i] = wrap160(posM_[i] - hmm_[i]);
        }
        posBL_ = wrap160(posBL_ - hmbl_);
        if (hclock < kHBlank) hmoveBlank_ = true;
        break;
    case 0x2B: hmp_[0] = hmp_[1] = hmm_[0] = hmm_[1] = hmbl_ = 0; break;
    case 0x2C: collision_ = 0; break;
    default: break;
    }
}

} // namespace rr

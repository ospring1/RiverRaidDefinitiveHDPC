// SPDX-License-Identifier: MIT
#include "palette.h"

#include <algorithm>
#include <cmath>

namespace rr {

std::array<uint32_t, 128> makeNtscPalette(const PaletteParams& p) {
    static constexpr float kLumaComposite[8] = {0.00f, 0.17f, 0.29f, 0.41f, 0.53f, 0.65f, 0.78f, 0.90f};
    static constexpr float kLumaRgb[8] = {0.02f, 0.16f, 0.30f, 0.44f, 0.58f, 0.71f, 0.84f, 0.96f};
    const float* kLuma = p.rgb ? kLumaRgb : kLumaComposite;
    const float chroma = p.rgb ? 1.55f : 1.0f;
    constexpr float kPi = 3.14159265358979f;
    std::array<uint32_t, 128> out{};
    for (int hue = 0; hue < 16; ++hue) {
        for (int lum = 0; lum < 8; ++lum) {
            float y = kLuma[lum];
            float u = 0, v = 0;
            if (hue == 0) {
                y = lum / 7.0f * 0.92f;
            } else {
                // Hue 1 (gold) ~168deg in the UV plane; ~26deg per step puts
                // hue 8 at blue (~346deg) and hue 13 at green (~216deg).
                const float deg = 168.0f - (hue - 1) * 26.0f + p.hueShiftDeg;
                const float a = deg * kPi / 180.0f;
                // Saturation drops slightly at the extremes of the luma range.
                const float s = p.saturation * chroma * (lum == 0 ? 0.6f : 1.0f) * 0.5f;
                u = s * std::cos(a);
                v = s * std::sin(a);
                y = 0.06f + y * 0.94f;
            }
            y = (y - 0.5f) * p.contrast + 0.5f;
            y *= p.brightness;
            float r = y + 1.140f * v;
            float g = y - 0.395f * u - 0.581f * v;
            float b = y + 2.032f * u;
            auto c8 = [](float c) { return uint32_t(std::clamp(c, 0.0f, 1.0f) * 255.0f + 0.5f); };
            out[hue * 8 + lum] = c8(r) | (c8(g) << 8) | (c8(b) << 16) | 0xFF000000u;
        }
    }
    return out;
}

} // namespace rr

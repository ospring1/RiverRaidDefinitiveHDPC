// NTSC palette, generated procedurally from the 2600's hue/luma encoding
// (16 hues x 8 lumas). Hue 1 sits on the color-burst phase; each hue step
// rotates ~25.7 degrees. Values are tunable from the launcher.
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>

namespace rr {

struct PaletteParams {
    // rgb = true: clean, saturated "RGB-modded console" look (brighter luma
    // spread, stronger chroma). false: softer composite-TV look.
    bool rgb = true;
    float saturation = 0.40f;
    float hueShiftDeg = -8.0f;
    float brightness = 1.0f;
    float contrast = 1.0f;
};

// Returns 128 entries (index = COLUxx >> 1), packed 0xAABBGGRR (RGBA8 little-endian).
std::array<uint32_t, 128> makeNtscPalette(const PaletteParams& p = {});

} // namespace rr

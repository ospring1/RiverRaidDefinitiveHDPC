// Presents the emulated frame at any window size: aspect handling, integer
// scaling, sharp-bilinear upscaling, CRT/scanline post effects and color grading.
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <vector>

#include "config.h"

namespace rr {

struct Rect { int x = 0, y = 0, w = 0, h = 0; };

class Renderer {
public:
    bool init();
    void shutdown();
    void upload(const uint32_t* rgba, int w, int h);
    // Draws into the current default framebuffer of size (fbW, fbH).
    void draw(int fbW, int fbH, const VideoSettings& v);
    Rect lastRect() const { return rect_; }
    // Reads back the window contents (RGBA, top-down) for screenshots.
    std::vector<uint32_t> readback(int fbW, int fbH);

private:
    Rect computeRect(int fbW, int fbH, const VideoSettings& v) const;
    bool ensureTarget(int w, int h);

    unsigned program_ = 0, vao_ = 0, tex_ = 0;
    // FXAA: the scaled picture is rendered into an offscreen target first.
    unsigned fxaaProgram_ = 0, fbo_ = 0, fboTex_ = 0;
    int fboW_ = 0, fboH_ = 0;
    int fxaaTex_ = -1, fxaaTexel_ = -1;
    int texW_ = 0, texH_ = 0;
    Rect rect_{};
    struct {
        int tex, texSize, outSize, filter, crt, scan, curv, vig, mask, bright, contrast, sat, gamma, vibrance;
    } u_{};
};

} // namespace rr

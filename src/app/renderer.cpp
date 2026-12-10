// SPDX-License-Identifier: MIT
#include "renderer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

#include "gl.h"

namespace rr {

namespace {
const char* kVS = R"(#version 330 core
out vec2 vUV;
void main() {
    // full-screen triangle strip without vertex buffers
    vec2 p = vec2((gl_VertexID & 1) * 2.0 - 1.0, (gl_VertexID >> 1) * 2.0 - 1.0);
    vUV = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    gl_Position = vec4(p, 0.0, 1.0);
}
)";

const char* kFS = R"(#version 330 core
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uTex;
uniform vec2 uTexSize;
uniform vec2 uOutSize;
uniform int uFilter;      // 0 nearest, 1 sharp bilinear, 2 bilinear
uniform int uCrt;         // 0 off, 1 scanlines, 2 full CRT
uniform float uScan, uCurv, uVig, uMask;
uniform float uBright, uContrast, uSat, uGamma, uVibrance;

vec3 sampleSource(vec2 uv) {
    if (uFilter == 0) {
        ivec2 t = ivec2(clamp(floor(uv * uTexSize), vec2(0.0), uTexSize - 1.0));
        return texelFetch(uTex, t, 0).rgb;
    }
    if (uFilter == 1) {
        // sharp bilinear: integer prescale emulated in the shader, then linear blend
        vec2 texel = uv * uTexSize;
        vec2 scale = max(floor(uOutSize / uTexSize), vec2(1.0));
        vec2 f = fract(texel);
        vec2 range = 0.5 - 0.5 / scale;
        vec2 cd = f - 0.5;
        vec2 ff = (cd - clamp(cd, -range, range)) * scale + 0.5;
        return texture(uTex, (floor(texel) + ff) / uTexSize).rgb;
    }
    return texture(uTex, uv).rgb;
}

void main() {
    vec2 uv = vUV;
    if (uCrt == 2 && uCurv > 0.0) {
        vec2 c = uv * 2.0 - 1.0;
        c *= 1.0 + (c.yx * c.yx) * uCurv;
        uv = c * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) { oColor = vec4(0, 0, 0, 1); return; }
    }
    vec3 col = sampleSource(uv);

    if (uCrt >= 1) {
        float line = fract(uv.y * uTexSize.y);
        float s = sin(line * 3.14159265);
        col *= mix(1.0, 0.25 + 0.95 * s * s, uScan);
        col *= 1.0 + uScan * 0.25;  // compensate brightness loss
    }
    if (uCrt == 2) {
        int m = int(mod(gl_FragCoord.x, 3.0));
        vec3 mask = vec3(m == 0 ? 1.0 : 1.0 - uMask, m == 1 ? 1.0 : 1.0 - uMask, m == 2 ? 1.0 : 1.0 - uMask);
        col *= mask * (1.0 + uMask * 0.5);
        float vig = 16.0 * uv.x * uv.y * (1.0 - uv.x) * (1.0 - uv.y);
        col *= mix(1.0, pow(clamp(vig, 0.0, 1.0), 0.3), uVig);
    }

    col = (col - 0.5) * uContrast + 0.5;
    col *= uBright;
    float l = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(vec3(l), col, uSat);
    // Vibrance: saturate muted colours more than already-vivid ones.
    float cmax = max(col.r, max(col.g, col.b));
    float cmin = min(col.r, min(col.g, col.b));
    col = mix(vec3(l), col, 1.0 + uVibrance * (1.0 - (cmax - cmin)));
    col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / uGamma));
    oColor = vec4(col, 1.0);
}
)";

// Lightweight FXAA-style edge smoothing: detect luma edges in a 3x3
// neighbourhood and blend along the edge direction.
const char* kFxaaFS = R"(#version 330 core
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uTex;
uniform vec2 uTexel;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 uv = vec2(vUV.x, 1.0 - vUV.y);  // offscreen target is stored bottom-up
    vec3 cM  = texture(uTex, uv).rgb;
    vec3 cNW = texture(uTex, uv + vec2(-1.0, -1.0) * uTexel).rgb;
    vec3 cNE = texture(uTex, uv + vec2( 1.0, -1.0) * uTexel).rgb;
    vec3 cSW = texture(uTex, uv + vec2(-1.0,  1.0) * uTexel).rgb;
    vec3 cSE = texture(uTex, uv + vec2( 1.0,  1.0) * uTexel).rgb;
    float lM = luma(cM), lNW = luma(cNW), lNE = luma(cNE), lSW = luma(cSW), lSE = luma(cSE);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) { oColor = vec4(cM, 1.0); return; }
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);
    float scale = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * scale, vec2(-8.0), vec2(8.0)) * uTexel;
    vec3 a = 0.5 * (texture(uTex, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uTex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uTex, uv - dir * 0.5).rgb + texture(uTex, uv + dir * 0.5).rgb);
    float lB = luma(b);
    oColor = vec4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
)";

unsigned compile(unsigned type, const char* src) {
    const unsigned s = gl::CreateShader(type);
    gl::ShaderSource(s, 1, &src, nullptr);
    gl::CompileShader(s);
    int ok = 0;
    gl::GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        gl::GetShaderInfoLog(s, sizeof(log), nullptr, log);
        SDL_Log("Shader compile error: %s", log);
    }
    return s;
}

unsigned link(const char* vsSrc, const char* fsSrc) {
    const unsigned vs = compile(GL_VERTEX_SHADER, vsSrc);
    const unsigned fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    const unsigned p = gl::CreateProgram();
    gl::AttachShader(p, vs);
    gl::AttachShader(p, fs);
    gl::LinkProgram(p);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    int ok = 0;
    gl::GetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        gl::GetProgramInfoLog(p, sizeof(log), nullptr, log);
        SDL_Log("Shader link error: %s", log);
        gl::DeleteProgram(p);
        return 0;
    }
    return p;
}
} // namespace

bool Renderer::init() {
    program_ = link(kVS, kFS);
    fxaaProgram_ = link(kVS, kFxaaFS);
    if (!program_) return false;
    if (fxaaProgram_) {
        fxaaTex_ = gl::GetUniformLocation(fxaaProgram_, "uTex");
        fxaaTexel_ = gl::GetUniformLocation(fxaaProgram_, "uTexel");
    }
    auto loc = [&](const char* n) { return gl::GetUniformLocation(program_, n); };
    u_ = {loc("uTex"), loc("uTexSize"), loc("uOutSize"), loc("uFilter"), loc("uCrt"), loc("uScan"),
          loc("uCurv"), loc("uVig"), loc("uMask"), loc("uBright"), loc("uContrast"), loc("uSat"), loc("uGamma"),
          loc("uVibrance")};
    gl::GenVertexArrays(1, &vao_);
    gl::GenTextures(1, &tex_);
    gl::BindTexture(GL_TEXTURE_2D, tex_);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return true;
}

bool Renderer::ensureTarget(int w, int h) {
    if (fbo_ && w == fboW_ && h == fboH_) return true;
    if (!fbo_) {
        gl::GenFramebuffers(1, &fbo_);
        gl::GenTextures(1, &fboTex_);
    }
    gl::BindTexture(GL_TEXTURE_2D, fboTex_);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl::BindFramebuffer(GL_FRAMEBUFFER, fbo_);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex_, 0);
    const bool ok = gl::CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    fboW_ = w;
    fboH_ = h;
    return ok;
}

void Renderer::shutdown() {
    if (fboTex_) gl::DeleteTextures(1, &fboTex_);
    if (fbo_) gl::DeleteFramebuffers(1, &fbo_);
    if (fxaaProgram_) gl::DeleteProgram(fxaaProgram_);
    fboTex_ = fbo_ = fxaaProgram_ = 0;
    if (tex_) gl::DeleteTextures(1, &tex_);
    if (vao_) gl::DeleteVertexArrays(1, &vao_);
    if (program_) gl::DeleteProgram(program_);
    tex_ = vao_ = program_ = 0;
}

void Renderer::upload(const uint32_t* rgba, int w, int h) {
    gl::BindTexture(GL_TEXTURE_2D, tex_);
    gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (w != texW_ || h != texH_) {
        gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        texW_ = w;
        texH_ = h;
    } else {
        gl::TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    }
}

Rect Renderer::computeRect(int fbW, int fbH, const VideoSettings& v) const {
    if (texW_ == 0 || texH_ == 0) return {0, 0, fbW, fbH};
    // Atari pixels are ~2x wider than tall; 4:3 is how a TV showed the picture.
    double aspect;
    switch (v.aspect) {
    case AspectMode::PixelPerfect: aspect = double(texW_ * 2) / texH_; break;
    case AspectMode::Stretch: return {0, 0, fbW, fbH};
    case AspectMode::Widescreen:
        // The game area is 4:3 at 160 px; wider frames carry extended edges.
        // The session sizes the extension to the window, so this fills it.
        if (double(fbW) / fbH >= 4.0 / 3.0) return {0, 0, fbW, fbH};
        aspect = 4.0 / 3.0;
        break;
    default: aspect = 4.0 / 3.0; break;
    }
    int w, h;
    if (v.integerScale && v.aspect != AspectMode::Stretch) {
        int sy = std::max(1, fbH / texH_);
        while (sy > 1 && int(std::lround(texH_ * sy * aspect)) > fbW) --sy;
        h = texH_ * sy;
        w = int(std::lround(h * aspect));
        if (v.aspect == AspectMode::PixelPerfect) w = texW_ * 2 * sy;
    } else if (double(fbW) / fbH > aspect) {
        h = fbH;
        w = int(std::lround(h * aspect));
    } else {
        w = fbW;
        h = int(std::lround(w / aspect));
    }
    return {(fbW - w) / 2, (fbH - h) / 2, w, h};
}

void Renderer::draw(int fbW, int fbH, const VideoSettings& v) {
    gl::Viewport(0, 0, fbW, fbH);
    gl::ClearColor(0, 0, 0, 1);
    gl::Clear(GL_COLOR_BUFFER_BIT);
    if (!texW_) return;
    rect_ = computeRect(fbW, fbH, v);
    const bool fxaa = v.antiAlias == AntiAlias::Fxaa && fxaaProgram_ && rect_.w > 0 && rect_.h > 0 &&
                      ensureTarget(rect_.w, rect_.h);
    if (fxaa) {
        gl::BindFramebuffer(GL_FRAMEBUFFER, fbo_);
        gl::Viewport(0, 0, rect_.w, rect_.h);
    } else {
        // GL viewport origin is bottom-left.
        gl::Viewport(rect_.x, fbH - rect_.y - rect_.h, rect_.w, rect_.h);
    }
    gl::UseProgram(program_);
    gl::ActiveTexture(GL_TEXTURE0);
    gl::BindTexture(GL_TEXTURE_2D, tex_);
    gl::Uniform1i(u_.tex, 0);
    gl::Uniform2f(u_.texSize, float(texW_), float(texH_));
    gl::Uniform2f(u_.outSize, float(rect_.w), float(rect_.h));
    gl::Uniform1i(u_.filter, int(v.filter));
    gl::Uniform1i(u_.crt, int(v.crt));
    gl::Uniform1f(u_.scan, v.scanlines);
    gl::Uniform1f(u_.curv, v.curvature);
    gl::Uniform1f(u_.vig, v.vignette);
    gl::Uniform1f(u_.mask, v.maskStrength);
    gl::Uniform1f(u_.bright, v.brightness);
    gl::Uniform1f(u_.contrast, v.contrast);
    gl::Uniform1f(u_.sat, v.saturation);
    gl::Uniform1f(u_.gamma, std::max(0.1f, v.gamma));
    gl::Uniform1f(u_.vibrance, v.vibrance);
    gl::BindVertexArray(vao_);
    gl::DrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    if (fxaa) {
        gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
        gl::Viewport(rect_.x, fbH - rect_.y - rect_.h, rect_.w, rect_.h);
        gl::UseProgram(fxaaProgram_);
        gl::BindTexture(GL_TEXTURE_2D, fboTex_);
        gl::Uniform1i(fxaaTex_, 0);
        gl::Uniform2f(fxaaTexel_, 1.0f / rect_.w, 1.0f / rect_.h);
        gl::DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    gl::BindVertexArray(0);
    gl::UseProgram(0);
    gl::Viewport(0, 0, fbW, fbH);
}

std::vector<uint32_t> Renderer::readback(int fbW, int fbH) {
    std::vector<uint32_t> px(size_t(fbW) * fbH);
    gl::PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl::ReadPixels(0, 0, fbW, fbH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < fbH / 2; ++y)
        std::swap_ranges(px.begin() + size_t(y) * fbW, px.begin() + size_t(y + 1) * fbW,
                         px.begin() + size_t(fbH - 1 - y) * fbW);
    return px;
}

} // namespace rr

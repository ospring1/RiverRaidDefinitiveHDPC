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
uniform float uBright, uContrast, uSat, uGamma;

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
    col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / uGamma));
    oColor = vec4(col, 1.0);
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
} // namespace

bool Renderer::init() {
    const unsigned vs = compile(GL_VERTEX_SHADER, kVS);
    const unsigned fs = compile(GL_FRAGMENT_SHADER, kFS);
    program_ = gl::CreateProgram();
    gl::AttachShader(program_, vs);
    gl::AttachShader(program_, fs);
    gl::LinkProgram(program_);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    int ok = 0;
    gl::GetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        gl::GetProgramInfoLog(program_, sizeof(log), nullptr, log);
        SDL_Log("Shader link error: %s", log);
        return false;
    }
    auto loc = [&](const char* n) { return gl::GetUniformLocation(program_, n); };
    u_ = {loc("uTex"), loc("uTexSize"), loc("uOutSize"), loc("uFilter"), loc("uCrt"), loc("uScan"),
          loc("uCurv"), loc("uVig"), loc("uMask"), loc("uBright"), loc("uContrast"), loc("uSat"), loc("uGamma")};
    gl::GenVertexArrays(1, &vao_);
    gl::GenTextures(1, &tex_);
    gl::BindTexture(GL_TEXTURE_2D, tex_);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return true;
}

void Renderer::shutdown() {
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
    // GL viewport origin is bottom-left.
    gl::Viewport(rect_.x, fbH - rect_.y - rect_.h, rect_.w, rect_.h);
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
    gl::BindVertexArray(vao_);
    gl::DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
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

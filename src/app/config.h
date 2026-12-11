// User settings, persisted to riverraid.ini next to the executable.
// SPDX-License-Identifier: MIT
#pragma once
#include <filesystem>
#include <string>

#include "input.h"

namespace rr {

enum class WindowMode : int { Windowed = 0, Borderless = 1, Exclusive = 2 };
enum class VSyncMode : int { Off = 0, On = 1, Adaptive = 2 };
enum class ScaleFilter : int { Nearest = 0, SharpBilinear = 1, Bilinear = 2 };
// Widescreen extends the picture sideways (river banks, road, status bar) to fill
// any window shape without distorting the game.
enum class AspectMode : int { Tv4x3 = 0, PixelPerfect = 1, Stretch = 2, Widescreen = 3 };
enum class CrtMode : int { Off = 0, Scanlines = 1, Crt = 2 };
enum class AntiAlias : int { Off = 0, Fxaa = 1 };
enum class RenderMode : int { Original = 0, Enhanced = 1 };
enum class CoopMode : int { Original = 0, Joint = 1, OwnIt = 2, Escort = 3 };

struct VideoSettings {
    WindowMode windowMode = WindowMode::Windowed;
    int windowW = 1280, windowH = 960;
    int fullscreenW = 0, fullscreenH = 0;   // 0 = desktop resolution
    float fullscreenHz = 0.0f;              // 0 = desktop refresh rate
    VSyncMode vsync = VSyncMode::On;
    int fpsLimit = 0;                       // 0 = unlimited (only applies with vsync off)
    bool showFps = false;
    RenderMode renderMode = RenderMode::Original;
    ScaleFilter filter = ScaleFilter::SharpBilinear;
    bool integerScale = false;
    AspectMode aspect = AspectMode::Widescreen;
    int runAhead = 1;                       // frames of run-ahead (removes the ROM's internal input lag)
    bool lowLatency = true;                 // wait for the GPU after each frame (no driver frame queue)
    bool widescreen = false;                // extend river banks (Enhanced renderer)
    CrtMode crt = CrtMode::Off;
    float scanlines = 0.35f, curvature = 0.08f, vignette = 0.25f, maskStrength = 0.15f;
    AntiAlias antiAlias = AntiAlias::Fxaa;  // defaults = the "Modern (Widescreen)" preset
    int msaa = 4;                           // Enhanced renderer: 0/2/4/8
    bool frameInterpolation = true;         // Enhanced renderer: smooth motion above 60 Hz
    float brightness = 1.0f, contrast = 1.0f, saturation = 1.0f, gamma = 1.0f;
    float paletteHue = -8.0f, paletteSaturation = 0.40f;
    int paletteMode = 1;                    // 0 = NTSC composite (soft), 1 = RGB vivid
    float vibrance = 0.35f;                 // boosts muted colours more than saturated ones
    bool hideHmoveBars = true;
    bool classicStatusBar = false;          // the game's original status bar instead of the port's
    bool hdTextures = true;                 // use packs from texture/ when present
};

struct AudioSettings {
    float master = 0.8f;
    bool mute = false;
    bool muteWhenUnfocused = true;
    bool lowPass = true;                    // soften the raw TIA square waves
    int bufferMs = 60;
};

struct GameSettings {
    CoopMode coop = CoopMode::Original;
    int players = 1;                        // 1 or 2 (original alternating mode)
    bool showModeSelect = true;             // mode menu over the game when it starts
    bool startAtBridge5 = false;            // ROM game variation 2/4
    bool difficultyA[2] = {false, false};   // B = beginner (default), A = expert
    bool colorTv = true;
    int saveSlot = 0;
    bool pauseOnFocusLoss = true;
    bool rewind = false;                    // TODO
};

struct UiSettings {
    std::string language = "en";            // "en" or "pt"
    float uiScale = 1.0f;
    bool skipLauncher = false;
};

struct Settings {
    VideoSettings video;
    AudioSettings audio;
    GameSettings game;
    UiSettings ui;
    InputBindings input;

    void load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
};

} // namespace rr

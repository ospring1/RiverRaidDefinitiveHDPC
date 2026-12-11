// SPDX-License-Identifier: MIT
#include "app.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cmath>
#include <ctime>

#include "gl.h"
#include "i18n.h"
#include "icon_data.h"
#include "log.h"
#include "ui.h"
#include "util/png_write.h"

namespace rr {

namespace {
double nowSeconds() { return double(SDL_GetTicksNS()) / 1e9; }
} // namespace

// ---------------------------------------------------------------------------
// Startup / shutdown
// ---------------------------------------------------------------------------
bool App::initWindow() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    const auto& v = settings.video;
    window = SDL_CreateWindow(tr("app.title"), std::max(320, v.windowW), std::max(240, v.windowH),
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        SDL_Log("Window: %s", SDL_GetError());
        return false;
    }
    // Window / taskbar icon (the project badge, embedded at build time).
    if (SDL_Surface* icon = SDL_CreateSurfaceFrom(kIconSize, kIconSize, SDL_PIXELFORMAT_RGBA32,
                                                  const_cast<uint8_t*>(kIconRgba), kIconSize * 4)) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
    gl_ = SDL_GL_CreateContext(window);
    if (!gl_ || !gl::load()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "River Raid PC Launcher",
                                 "OpenGL 3.3 is required but could not be initialized.", window);
        return false;
    }
    SDL_GL_MakeCurrent(window, gl_);
    auto glStr = [](GLenum e) { const GLubyte* s = gl::GetString(e); return s ? reinterpret_cast<const char*>(s) : "?"; };
    RR_LOG("GPU: %s | %s | OpenGL %s", glStr(GL_VENDOR), glStr(GL_RENDERER), glStr(GL_VERSION));
    if (const SDL_DisplayMode* d = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window)))
        RR_LOG("Display: %dx%d @ %.2f Hz", d->w, d->h, double(d->refresh_rate));
    applyVSync();
    applyWindowMode();
    const bool ok = renderer.init();
    if (!ok) RR_LOG("ERROR: renderer initialization failed");
    return ok;
}

void App::initImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.IniFilename = nullptr;  // layout is fixed; settings live in riverraid.ini

    // A system font with full Latin coverage (accents for Portuguese).
    const char* candidates[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
    };
    bool loaded = false;
    for (const char* f : candidates)
        if (SDL_GetPathInfo(f, nullptr)) {
            loaded = io.Fonts->AddFontFromFileTTF(f, 18.0f) != nullptr;
            if (loaded) break;
        }
    if (!loaded) io.Fonts->AddFontDefault();

    ui::applyStyle(settings.ui.uiScale);
    ImGui_ImplSDL3_InitForOpenGL(window, gl_);
    ImGui_ImplOpenGL3_Init("#version 330");
}

int App::run(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    paths = Paths::init();
    logfile::init(paths.log);
    RR_LOG("Platform: %s, %d CPU cores, %d MB RAM", SDL_GetPlatform(), SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM());
    settings.load(paths.config);
    setLanguage(settings.ui.language);
    input.bindings = settings.input;

    if (!initWindow()) return 1;
    initImGui();
    input.init();
    audio.init();
    applyPalette();

    // --smoke-test N : start the game, run N seconds, screenshot, exit (CI/testing)
    double smokeSeconds = 0;
    // --mode N : start directly in mode N (0..3), skipping the mode menu
    // --bot-p2  : a scripted player 2 (moves and fires) for automated co-op tests
    int smokeMode = -1;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--smoke-test" && i + 1 < argc) smokeSeconds = std::atof(argv[i + 1]);
        if (a == "--mode" && i + 1 < argc) smokeMode = std::atoi(argv[i + 1]);
        if (a == "--bot-p2") botP2_ = true;
        if (a == "--test-crash") {  // checks the crash report (log + minidump)
            RR_LOG("Crash test requested");
            volatile int* p = nullptr;
            *p = 1;
        }
    }

    // A ROM path on the command line (or dropped on the exe) is copied to game/.
    if (argc > 1 && argv[1][0] != '-') {
        const RomInfo r = loadRom(pathFromUtf8(argv[1]));
        if (!r.data4k.empty()) {
            std::error_code ec;
            std::filesystem::copy_file(r.path, paths.game / r.path.filename(),
                                       std::filesystem::copy_options::overwrite_existing, ec);
        }
    }
    rescanRom();
    if ((settings.ui.skipLauncher || smokeSeconds > 0) && !rom.data4k.empty()) startGame();
    if (smokeMode >= 0 && game.active()) chooseMode(std::clamp(smokeMode, 0, kNumModes - 1));
    const double smokeEnd = smokeSeconds > 0 ? nowSeconds() + smokeSeconds : 0;
    int smokeStage = 0;

    lastTicks_ = SDL_GetTicksNS();
    while (!quit) {
        if (smokeEnd > 0) {
            if (smokeStage == 0 && nowSeconds() >= smokeEnd) { screenshot(); smokeStage = 1; }
            else if (smokeStage == 1) smokeStage = 2;
            else if (smokeStage == 2) quit = true;
        }
        const uint64_t t = SDL_GetTicksNS();
        const double dt = std::min(0.25, double(t - lastTicks_) / 1e9);
        lastTicks_ = t;

        handleEvents();
        updateGame(dt);
        render();

        // Optional frame limiter when VSync is off.
        const auto& v = settings.video;
        if (v.vsync == VSyncMode::Off && v.fpsLimit > 0) {
            const double target = 1.0 / v.fpsLimit;
            const double spent = double(SDL_GetTicksNS() - t) / 1e9;
            if (spent < target) SDL_DelayPrecise(uint64_t((target - spent) * 1e9));
        }
        if (!focused && screen == Screen::Launcher) SDL_Delay(10);
    }
    shutdown();
    return 0;
}

void App::shutdown() {
    settings.input = input.bindings;
    saveSettings();
    input.shutdown();
    audio.shutdown();
    renderer.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (gl_) SDL_GL_DestroyContext(gl_);
    if (window) SDL_DestroyWindow(window);
    logfile::shutdown();
    SDL_Quit();
}

// ---------------------------------------------------------------------------
// Settings application
// ---------------------------------------------------------------------------
void App::applyVSync() {
    switch (settings.video.vsync) {
    case VSyncMode::Off: SDL_GL_SetSwapInterval(0); break;
    case VSyncMode::Adaptive:
        if (!SDL_GL_SetSwapInterval(-1)) SDL_GL_SetSwapInterval(1);
        break;
    default: SDL_GL_SetSwapInterval(1); break;
    }
}

void App::applyWindowMode() {
    auto& v = settings.video;
    switch (v.windowMode) {
    case WindowMode::Windowed:
        SDL_SetWindowFullscreen(window, false);
        SDL_SetWindowSize(window, std::max(320, v.windowW), std::max(240, v.windowH));
        break;
    case WindowMode::Borderless:
        SDL_SetWindowFullscreenMode(window, nullptr);
        SDL_SetWindowFullscreen(window, true);
        break;
    case WindowMode::Exclusive: {
        const SDL_DisplayID d = SDL_GetDisplayForWindow(window);
        const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(d);
        const int w = v.fullscreenW > 0 ? v.fullscreenW : (desk ? desk->w : 1920);
        const int h = v.fullscreenH > 0 ? v.fullscreenH : (desk ? desk->h : 1080);
        const float hz = v.fullscreenHz > 0 ? v.fullscreenHz : (desk ? desk->refresh_rate : 60.0f);
        SDL_DisplayMode mode{};
        if (SDL_GetClosestFullscreenDisplayMode(d, w, h, hz, true, &mode)) SDL_SetWindowFullscreenMode(window, &mode);
        else SDL_SetWindowFullscreenMode(window, nullptr);
        SDL_SetWindowFullscreen(window, true);
        break;
    }
    }
    SDL_SyncWindow(window);
}

void App::applyPalette() {
    PaletteParams p;
    p.hueShiftDeg = settings.video.paletteHue;
    p.saturation = settings.video.paletteSaturation;
    p.rgb = settings.video.paletteMode == 1;
    game.setPalette(p);
    game.setHideHmoveBars(settings.video.hideHmoveBars);
    game.setClassicStatusBar(settings.video.classicStatusBar);
}

void App::saveSettings() {
    settings.input = input.bindings;
    settings.save(paths.config);
}

// ---------------------------------------------------------------------------
// ROM / game flow
// ---------------------------------------------------------------------------
void App::rescanRom() {
    rom = findRom(paths.game);
    if (rom.data4k.empty()) RR_LOG("ROM: none found in game/");
    else
        RR_LOG("ROM: %s | MD5 %s | %s%s", pathToUtf8(rom.path.filename()).c_str(), rom.md5.c_str(), rom.variant.c_str(),
               rom.supported() ? "" : " (unknown dump: plain mode)");
}

void App::browseRom() {
    static const SDL_DialogFileFilter filters[] = {{"Atari 2600 ROM", "a26;bin;rom"}};
    SDL_ShowOpenFileDialog(
        [](void* user, const char* const* files, int) {
            auto* self = static_cast<App*>(user);
            if (!files || !files[0]) return;
            const auto src = pathFromUtf8(files[0]);
            std::error_code ec;
            std::filesystem::copy_file(src, self->paths.game / src.filename(),
                                       std::filesystem::copy_options::overwrite_existing, ec);
            self->rescanRom();
        },
        this, window, filters, 1, nullptr, false);
}

void App::openFolder(const std::filesystem::path& p) {
    const std::string url = "file:///" + pathToUtf8(p);
    SDL_OpenURL(url.c_str());
}

namespace {
CoopRules coopRules(CoopMode m) {
    switch (m) {
    case CoopMode::Joint: return CoopRules::Joint;
    case CoopMode::OwnIt: return CoopRules::OwnIt;
    default: return CoopRules::Off;
    }
}
} // namespace

int App::modeIndex(const GameSettings& g) {
    if (g.coop == CoopMode::Joint) return 2;
    if (g.coop == CoopMode::OwnIt) return 3;
    return g.players == 2 ? 1 : 0;
}

void App::chooseMode(int index) {
    auto& g = settings.game;
    switch (index) {
    case 1: g.coop = CoopMode::Original; g.players = 2; break;
    case 2: g.coop = CoopMode::Joint; g.players = 2; break;
    case 3: g.coop = CoopMode::OwnIt; g.players = 2; break;
    default: g.coop = CoopMode::Original; g.players = 1; break;
    }
    saveSettings();
    modeSelectOpen = false;
    menuOpen = false;
    paused = false;
    if (screen == Screen::Playing && game.active()) game.begin(g.players, coopRules(g.coop));
    RR_LOG("Mode: %s", tr(kModeKeys[std::clamp(index, 0, kNumModes - 1)]));
    osd(tr(kModeKeys[std::clamp(index, 0, kNumModes - 1)]));
}

void App::openModeSelect() {
    if (screen != Screen::Playing) return;
    menuOpen = false;
    modeSelectOpen = true;
    modeCursor = modeIndex(settings.game);
}

void App::confirmModeSelect() {
    if (modeCursor < kNumModes) chooseMode(modeCursor);
    else if (modeCursor == kNumModes) { modeSelectOpen = false; menuOpen = true; }  // settings
    else backToLauncher();
}

void App::startGame() {
    if (rom.data4k.empty()) return;
    const auto& g = settings.game;
    // With the mode menu the ROM boots to its idle title screen behind the menu;
    // otherwise the last used mode starts right away.
    const auto& v = settings.video;
    RR_LOG("Game start: window mode %d, %dx%d, vsync %d, fps limit %d, run-ahead %d", int(v.windowMode), v.windowW,
           v.windowH, int(v.vsync), v.fpsLimit, v.runAhead);
    if (!game.start(rom, g.players, coopRules(g.coop), !g.showModeSelect)) {
        RR_LOG("ERROR: the game could not start");
        return;
    }
    applyPalette();
    audio.clear();
    emuAccum_ = 0;
    screen = Screen::Playing;
    menuOpen = false;
    paused = false;
    modeSelectOpen = false;
    if (g.showModeSelect) openModeSelect();
}

void App::backToLauncher() {
    RR_LOG("Back to launcher");
    game.stop();
    audio.clear();
    screen = Screen::Launcher;
    menuOpen = false;
    modeSelectOpen = false;
    SDL_SetWindowRelativeMouseMode(window, false);
    SDL_SetWindowMouseGrab(window, false);
    ImGui::GetIO().ConfigFlags &= ~(ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse);
    SDL_ShowCursor();
}

std::filesystem::path App::slotPath(int slot) const {
    return paths.states / ("slot" + std::to_string(slot) + ".rrstate");
}

void App::saveState() {
    if (!game.active()) return;
    const int slot = settings.game.saveSlot;
    char msg[128];
    if (game.saveState(slotPath(slot)) == StateResult::Ok) SDL_snprintf(msg, sizeof(msg), tr("osd.saved"), slot);
    else SDL_snprintf(msg, sizeof(msg), "%s", "Save failed");
    RR_LOG("Save state slot %d: %s", slot, msg);
    osd(msg);
}

void App::loadState() {
    if (!game.active()) return;
    const int slot = settings.game.saveSlot;
    char msg[128];
    switch (game.loadState(slotPath(slot))) {
    case StateResult::Ok: SDL_snprintf(msg, sizeof(msg), tr("osd.loaded"), slot); audio.clear(); break;
    case StateResult::Empty: SDL_snprintf(msg, sizeof(msg), tr("osd.no_state"), slot); break;
    default: SDL_snprintf(msg, sizeof(msg), tr("osd.bad_state"), slot); break;
    }
    RR_LOG("Load state slot %d: %s", slot, msg);
    osd(msg);
}

void App::screenshot() { wantScreenshot_ = true; }

void App::osd(const std::string& text, double seconds) {
    osdText = text;
    osdUntil = nowSeconds() + seconds;
}

// ---------------------------------------------------------------------------
// Events / input
// ---------------------------------------------------------------------------
void App::handleEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        // While rebinding, raw input goes to the capture, not to ImGui.
        if (input.capturing()) {
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) {
                input.cancelCapture();
                bindingPlayer = -1;
                continue;
            }
            input.handleEvent(e);
            Binding b;
            if (input.takeCaptured(b) && bindingPlayer >= 0) {
                input.bindings.map[bindingPlayer][bindingAction][bindingSlot] = b;
                bindingPlayer = -1;
                saveSettings();
            }
            if (e.type == SDL_EVENT_QUIT) quit = true;
            continue;
        }
        ImGui_ImplSDL3_ProcessEvent(&e);
        input.handleEvent(e);
        switch (e.type) {
        case SDL_EVENT_QUIT: quit = true; break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: focused = true; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: focused = false; break;
        case SDL_EVENT_WINDOW_RESIZED:
            if (settings.video.windowMode == WindowMode::Windowed && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)) {
                settings.video.windowW = e.window.data1;
                settings.video.windowH = e.window.data2;
            }
            break;
        case SDL_EVENT_DROP_FILE: {
            const RomInfo r = loadRom(pathFromUtf8(e.drop.data));
            if (!r.data4k.empty()) {
                std::error_code ec;
                std::filesystem::copy_file(r.path, paths.game / r.path.filename(),
                                           std::filesystem::copy_options::overwrite_existing, ec);
                rescanRom();
            }
            break;
        }
        default: break;
        }
    }

    input.beginFrame();
    if (input.capturing()) return;

    // Global hotkeys
    if (input.pressed(0, Action::Fullscreen)) {
        auto& wm = settings.video.windowMode;
        wm = (wm == WindowMode::Windowed) ? WindowMode::Borderless : WindowMode::Windowed;
        applyWindowMode();
        saveSettings();
    }
    if (input.pressed(0, Action::ToggleFps)) {
        settings.video.showFps = !settings.video.showFps;
        saveSettings();
    }
    if (input.pressed(0, Action::Screenshot)) screenshot();
    if (input.pressed(0, Action::OnePlayer)) chooseMode(0);
    if (input.pressed(0, Action::TwoPlayers)) chooseMode(1);

    if (screen == Screen::Playing && modeSelectOpen) {
        // Mode menu: either player's directions move, fire/start confirm.
        auto any = [&](Action a) { return input.pressed(0, a) || input.pressed(1, a); };
        const int count = kNumModes + 2;
        if (any(Action::Up)) modeCursor = (modeCursor + count - 1) % count;
        if (any(Action::Down)) modeCursor = (modeCursor + 1) % count;
        if (any(Action::Fire) || input.pressed(0, Action::Start)) confirmModeSelect();
        else if (input.pressed(0, Action::Menu)) { modeSelectOpen = false; menuOpen = true; }
    } else if (screen == Screen::Playing) {
        if (input.pressed(0, Action::Menu)) menuOpen = !menuOpen;
        if (!menuOpen) {
            if (input.pressed(0, Action::Pause)) paused = !paused;
            if (input.pressed(0, Action::SaveState)) saveState();
            if (input.pressed(0, Action::LoadState)) loadState();
            if (input.pressed(0, Action::NextSlot) || input.pressed(0, Action::PrevSlot)) {
                int& s = settings.game.saveSlot;
                s = (s + (input.pressed(0, Action::NextSlot) ? 1 : 9)) % 10;
                char msg[64];
                SDL_snprintf(msg, sizeof(msg), tr("osd.slot"), s);
                osd(msg);
            }
        }
    }
    if (screen == Screen::Playing) {
        // Hide the cursor while flying; capture it only if mouse steering is bound.
        bool mouseAxis = false;
        for (const auto& pl : input.bindings.map)
            for (const auto& act : pl)
                for (const auto& b : act) mouseAxis = mouseAxis || b.type == Binding::Type::MouseAxis;
        // Holding Alt temporarily frees the cursor (like a "focus mode" escape hatch).
        const bool altHeld = (SDL_GetModState() & SDL_KMOD_ALT) != 0;
        const bool flying = !menuOpen && !modeSelectOpen && focused && !altHeld;
        const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
        SDL_SetWindowRelativeMouseMode(window, flying && mouseAxis);
        // In fullscreen keep the pointer inside the game window (multi-monitor setups).
        SDL_SetWindowMouseGrab(window, flying && fullscreen);
        // The ImGui backend re-shows the cursor every frame unless told not to.
        ImGuiIO& io = ImGui::GetIO();
        if (flying) {
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse;
            SDL_HideCursor();
        } else {
            io.ConfigFlags &= ~(ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse);
            SDL_ShowCursor();
        }
    }
}

ConsoleInput App::buildConsoleInput() const {
    ConsoleInput ci;
    for (int p = 0; p < 2; ++p) {
        ci.port[p].up = input.down(p, Action::Up);
        ci.port[p].down = input.down(p, Action::Down);
        ci.port[p].left = input.down(p, Action::Left);
        ci.port[p].right = input.down(p, Action::Right);
        ci.port[p].fire = input.down(p, Action::Fire);
    }
    if (botP2_) {
        // Weaves left/right and fires in bursts; holds "up" to scroll.
        const uint64_t f = SDL_GetTicksNS() / 16666667ull;
        ci.port[1].left = (f / 45) % 2 == 0;
        ci.port[1].right = !ci.port[1].left;
        ci.port[1].fire = (f % 12) < 3;
        ci.port[1].up = (f % 200) < 100;
    }
    // Outside co-op only one jet flies at a time, so both control sets (WASD and
    // arrows, both gamepads) steer it. In co-op each player keeps their own.
    if (settings.game.coop == CoopMode::Original) {
        PlayerPort& a = ci.port[0];
        const PlayerPort& b = ci.port[1];
        a.up |= b.up; a.down |= b.down; a.left |= b.left; a.right |= b.right; a.fire |= b.fire;
        ci.port[1] = a;
    }
    if (modeSelectOpen) {  // the menu owns the input; the ROM idles behind it
        ci.port[0] = ci.port[1] = PlayerPort{};
        ci.reset = ci.select = false;
        ci.difficultyA[0] = settings.game.difficultyA[0];
        ci.difficultyA[1] = settings.game.difficultyA[1];
        ci.colorTv = settings.game.colorTv;
        return ci;
    }
    ci.reset = input.down(0, Action::Start);
    ci.select = input.down(0, Action::Select);
    ci.difficultyA[0] = settings.game.difficultyA[0];
    ci.difficultyA[1] = settings.game.difficultyA[1];
    ci.colorTv = settings.game.colorTv;
    return ci;
}

void App::updateGame(double dt) {
    if (screen != Screen::Playing || !game.active()) return;
    const bool focusPause = !focused && settings.game.pauseOnFocusLoss;
    if (menuOpen || paused || focusPause) {
        emuAccum_ = 0;
        return;
    }
    // Fixed-timestep emulation at the ROM's real frame rate. The rate is nudged
    // by +-0.5% to keep the audio queue near its target (dynamic rate control).
    const double target = settings.audio.bufferMs / 1000.0;
    const double q = audio.queuedSeconds();
    double rate = game.frameRate();
    if (q < target * 0.5) rate *= 1.005;
    else if (q > target * 1.5) rate *= 0.995;
    const bool ff = input.down(0, Action::FastForward);
    emuAccum_ += dt * (ff ? 4.0 : 1.0);
    const double frameDur = 1.0 / rate;

    // Widescreen: extend the picture by enough source pixels to fill the window.
    int fbW = 0, fbH = 0;
    SDL_GetWindowSizeInPixels(window, &fbW, &fbH);
    int ext = 0;
    if (settings.video.aspect == AspectMode::Widescreen && fbH > 0) {
        const double srcW = 160.0 * (double(fbW) / fbH) * 0.75;
        ext = std::max(0, int(std::ceil((srcW - 160.0) / 2.0)));
    }
    game.setWidescreenExtend(ext);

    int ran = 0;
    const ConsoleInput ci = buildConsoleInput();
    while (emuAccum_ >= frameDur && ran < (ff ? 8 : 4)) {
        // Run-ahead only for the last frame of a batch (earlier ones aren't shown).
        const bool last = emuAccum_ - frameDur < frameDur;
        game.runFrame(ci, (last && !ff) ? settings.video.runAhead : 0);
        const bool silent = ff || (!focused && settings.audio.muteWhenUnfocused);
        audio.push(game.audio(), settings.audio, silent);
        game.clearAudio();
        emuAccum_ -= frameDur;
        ++ran;
    }
    if (emuAccum_ > frameDur * 4) emuAccum_ = 0;  // fell behind: don't spiral
    if (ran) renderer.upload(game.frame().data(), game.outW(), game.outH());
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
void App::render() {
    int fbW = 0, fbH = 0;
    SDL_GetWindowSizeInPixels(window, &fbW, &fbH);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    if (screen == Screen::Playing) {
        renderer.draw(fbW, fbH, settings.video);
        if (menuOpen) ui::drawPauseMenu(*this);
        else if (modeSelectOpen) ui::drawModeSelect(*this);
    } else {
        gl::Viewport(0, 0, fbW, fbH);
        gl::ClearColor(0.05f, 0.07f, 0.12f, 1.0f);
        gl::Clear(GL_COLOR_BUFFER_BIT);
        ui::drawLauncher(*this);
    }
    ui::drawOverlay(*this);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    if (wantScreenshot_) {
        wantScreenshot_ = false;
        const auto px = renderer.readback(fbW, fbH);
        char name[64];
        const std::time_t tt = std::time(nullptr);
        std::strftime(name, sizeof(name), "riverraid_%Y%m%d_%H%M%S.png", std::localtime(&tt));
        if (writePngRgba(paths.screenshots / name, fbW, fbH, px.data())) osd(tr("osd.screenshot"));
    }
    SDL_GL_SwapWindow(window);
    // Low-latency mode: block until the GPU is done so the driver cannot queue
    // extra frames (each queued frame is ~16 ms of input lag with VSync on).
    if (settings.video.lowLatency) gl::Finish();

    // FPS counter (presented frames)
    ++fpsFrames_;
    const double n = nowSeconds();
    if (fpsTimer_ == 0) fpsTimer_ = n;
    if (n - fpsTimer_ >= 0.5) {
        fps = fpsFrames_ / (n - fpsTimer_);
        frameMs = 1000.0 / std::max(1.0, fps);
        fpsFrames_ = 0;
        fpsTimer_ = n;
    }
}

} // namespace rr

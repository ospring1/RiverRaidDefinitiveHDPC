// Application shell: window/GL context, main loop, launcher <-> game flow.
// SPDX-License-Identifier: MIT
#pragma once
#include <SDL3/SDL.h>

#include <string>

#include "audio.h"
#include "config.h"
#include "game_session.h"
#include "input.h"
#include "paths.h"
#include "renderer.h"

namespace rr {

class App {
public:
    int run(int argc, char** argv);

    // --- used by the UI ---
    enum class Screen { Launcher, Playing };
    Screen screen = Screen::Launcher;
    bool menuOpen = false;
    bool paused = false;
    bool quit = false;
    int players = 1;
    int bindingPlayer = -1, bindingAction = -1, bindingSlot = -1;  // active rebind capture

    Paths paths;
    Settings settings;
    Input input;
    Renderer renderer;
    Audio audio;
    GameSession game;
    RomInfo rom;
    SDL_Window* window = nullptr;

    void startGame();
    void backToLauncher();
    void rescanRom();
    void browseRom();
    void openFolder(const std::filesystem::path& p);
    void applyWindowMode();
    void applyVSync();
    void applyPalette();
    void saveSettings();
    void saveState();
    void loadState();
    void screenshot();
    void osd(const std::string& text, double seconds = 2.5);

    std::string osdText;
    double osdUntil = 0;
    double fps = 0;
    double frameMs = 0;
    bool focused = true;

private:
    bool initWindow();
    void initImGui();
    void handleEvents();
    void updateGame(double dt);
    void render();
    void shutdown();
    ConsoleInput buildConsoleInput() const;
    std::filesystem::path slotPath(int slot) const;

    SDL_GLContext gl_ = nullptr;
    double emuAccum_ = 0;
    uint64_t lastTicks_ = 0;
    bool wantScreenshot_ = false;
    int fpsFrames_ = 0;
    double fpsTimer_ = 0;
};

} // namespace rr

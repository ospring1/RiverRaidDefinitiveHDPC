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
    int bindingPlayer = -1, bindingAction = -1, bindingSlot = -1;  // active rebind capture

    Paths paths;
    Settings settings;
    Input input;
    Renderer renderer;
    Audio audio;
    GameSession game;
    RomInfo rom;
    SDL_Window* window = nullptr;

    // Game modes (in-game mode menu and the Game tab share this list).
    static constexpr int kNumModes = 4;
    static constexpr const char* kModeKeys[kNumModes] = {
        "mode.one_player", "mode.two_alternating", "mode.coop_team", "mode.coop_rivals"};
    static constexpr const char* kModeHintKeys[kNumModes] = {
        "mode.hint.one_player", "mode.hint.two_alternating", "mode.hint.coop_team", "mode.hint.coop_rivals"};
    static int modeIndex(const GameSettings& g);
    void chooseMode(int index);        // saves it and (re)starts the game in that mode
    void openModeSelect();
    void confirmModeSelect();          // acts on modeCursor
    bool modeSelectOpen = false;
    int modeCursor = 0;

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
    bool botP2_ = false;   // automated co-op test (--bot-p2)
    int fpsFrames_ = 0;
    double fpsTimer_ = 0;
};

} // namespace rr

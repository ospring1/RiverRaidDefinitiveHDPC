// A running game: owns the emulated console, converts frames for display,
// maps player input to the console ports and handles save states.
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "config.h"
#include "coop.h"
#include "core/atari2600.h"
#include "core/palette.h"
#include "core/rom.h"

namespace rr {

struct PlayerPort { bool up = false, down = false, left = false, right = false, fire = false; };

struct ConsoleInput {
    PlayerPort port[2];
    bool reset = false, select = false;
    bool difficultyA[2] = {false, false};
    bool colorTv = true;
};

enum class StateResult { Ok, Empty, Incompatible, IoError };

class GameSession {
public:
    // Boots the ROM. With autoStart=false the console is left idle (title
    // screen) until begin() picks a mode, e.g. behind the mode-select menu.
    bool start(const RomInfo& rom, int players, CoopRules coop = CoopRules::Off, bool autoStart = true);
    // (Re)starts a game: original 1/2 players (alternating) or a co-op mode.
    void begin(int players, CoopRules coop);
    const Coop& coop() const { return coop_; }
    void stop() { vcs_.reset(); }
    bool active() const { return vcs_ != nullptr; }

    // Runs one emulated frame. With runAhead > 0 the displayed frame is taken
    // that many frames in the future (then the state is rolled back), which
    // hides the ROM's own one-frame input delay.
    void runFrame(const ConsoleInput& in, int runAhead = 0);
    void setPalette(const PaletteParams& p) { palette_ = makeNtscPalette(p); }
    void setHideHmoveBars(bool on) { hideHmove_ = on; }
    // true = the game's original status bar; false = the port's own bar.
    void setClassicStatusBar(bool on) { coop_.setClassicBar(on); }
    // Extra source pixels added on each side to fill wide screens.
    void setWidescreenExtend(int px) { extend_ = px < 0 ? 0 : (px > 400 ? 400 : px); }
    // Restarts with 1 or 2 players (like flipping GAME SELECT and pressing RESET).
    void selectPlayers(int players);
    int players() const { return players_; }

    // Display frame (RGBA, outW() x outH())
    int outW() const { return outW_; }
    int outH() const { return outH_; }
    const std::vector<uint32_t>& frame() const { return rgba_; }
    const std::vector<uint8_t>& audio() const { return vcs_->tia.audioOut; }
    void clearAudio() { vcs_->tia.audioOut.clear(); }
    double frameRate() const { return frameRate_; }

    StateResult saveState(const std::filesystem::path& file) const;
    StateResult loadState(const std::filesystem::path& file);

    Atari2600& machine() { return *vcs_; }
    const RomInfo& rom() const { return rom_; }

private:
    void convertFrame();

    std::unique_ptr<Atari2600> vcs_;
    Coop coop_;
    RomInfo rom_;
    std::array<uint32_t, 128> palette_ = makeNtscPalette();
    std::vector<uint32_t> rgba_ = std::vector<uint32_t>(size_t(160) * 200, 0xFF000000u);
    int outW_ = 160, outH_ = 200;
    int extend_ = 0;
    int cropTop_ = -1, cropBottom_ = -1;
    bool hideHmove_ = true;
    int pendingStart_ = 0;   // frames left holding RESET after start()
    int players_ = 1;
    double frameRate_ = 60.0;
    uint64_t lastCycles_ = 0;
};

} // namespace rr

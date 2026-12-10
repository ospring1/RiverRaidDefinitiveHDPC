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
    bool start(const RomInfo& rom, int players);
    void stop() { vcs_.reset(); }
    bool active() const { return vcs_ != nullptr; }

    void runFrame(const ConsoleInput& in);
    void setPalette(const PaletteParams& p) { palette_ = makeNtscPalette(p); }
    void setHideHmoveBars(bool on) { hideHmove_ = on; }

    // Display frame (RGBA, kOutW x kOutH)
    static constexpr int kOutW = 160;
    static constexpr int kOutH = 210;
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
    RomInfo rom_;
    std::array<uint32_t, 128> palette_ = makeNtscPalette();
    std::vector<uint32_t> rgba_ = std::vector<uint32_t>(size_t(kOutW) * kOutH, 0xFF000000u);
    int cropTop_ = -1;
    bool hideHmove_ = true;
    int pendingStart_ = 0;   // frames left holding RESET after start()
    int players_ = 1;
    double frameRate_ = 60.0;
    uint64_t lastCycles_ = 0;
};

} // namespace rr

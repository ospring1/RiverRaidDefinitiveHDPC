// Simultaneous two-player co-op layered over the unmodified ROM.
//
// The ROM only knows one jet. Player 1 flies the ROM's jet; player 2's jet is
// simulated here and drawn over the TIA frame. Collisions are done in software
// against the per-pixel layer mask of the frame, and player 2's missile hits
// are handed to the ROM (through its "missile hit" byte) so explosions, sound
// and scoring stay exactly the original ones.
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace rr {

class Atari2600;
struct PlayerPort;

enum class CoopRules : int { Off = 0, Joint = 1, OwnIt = 2 };

struct CoopJet {
    float x = 69.0f;          // left edge in TIA pixels (0..159)
    float vx = 0.0f;
    bool alive = true;
    int lives = 3;
    uint32_t score = 0;
    int explodeTimer = 0;     // frames left in the explosion animation
    int respawnTimer = 0;     // frames until the jet comes back
    int invulnerable = 0;     // frames of spawn protection (jet blinks)
    bool missile = false;
    float missileX = 0.0f, missileY = 0.0f;   // missileY is a frame row
    bool fireHeld = false;
};

// Plain data so it can be copied around the run-ahead rollback.
struct CoopState {
    CoopJet p2;
    uint32_t p1Score = 0;
    uint32_t teamScore = 0;
    int pendingHit = -1;      // ROM block index to report as hit by player 2
    bool injected = false;    // the ROM consumed pendingHit during this frame
    bool running = false;     // ROM gameplay (not intro scroll / game over)
    bool parked = false;      // jet shown waiting for take-off
    bool gameOver = false;
    uint64_t frame = 0;
};

class Coop {
public:
    void setRules(CoopRules r) { rules_ = r; }
    CoopRules rules() const { return rules_; }
    bool active() const { return rules_ != CoopRules::Off; }

    void attach(Atari2600& vcs);          // installs the ROM hook / line tags
    void reset();                         // new game
    void afterStateLoad();                // P2 re-enters safely after F8

    // Input for this frame. Player 2 shares the scroll speed control with
    // player 1, so the port for the ROM is adjusted here.
    void preFrame(PlayerPort& romPort, const PlayerPort& p2);
    void postFrame(Atari2600& vcs);       // simulate player 2 on the new frame
    // Draws player 2 into the converted RGBA frame.
    void draw(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0) const;

    // HUD helpers
    int p1Lives(const Atari2600& vcs) const;
    CoopState state;

private:
    void captureSprite(const Atari2600& vcs);
    void crash(Atari2600& vcs);
    void respawnNear(const Atari2600& vcs, int protectFrames);
    void parkSymmetric(Atari2600& vcs);
    void addLife();

    CoopRules rules_ = CoopRules::Off;
    bool up_ = false, down_ = false, left_ = false, right_ = false, fire_ = false;
    bool romLeftRight_ = false;
    // Jet sprite captured from the ROM's own jet (rows of an 8-pixel mask).
    std::array<uint8_t, 24> sprite_{};
    int spriteH_ = 0;
    int spriteW_ = 7;
    int p2Slot_ = -1;                     // player 2's fixed take-off / respawn X
    int jetTop_ = 183;                    // first frame row of the jet
};

} // namespace rr

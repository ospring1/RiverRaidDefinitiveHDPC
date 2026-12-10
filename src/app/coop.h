// Simultaneous two-player co-op layered over the unmodified ROM.
//
// The ROM only knows one jet. One player (the "ROM pilot") flies the ROM's
// jet; the other player's jet is simulated here and drawn over the TIA frame.
// Collisions are done in software against the per-pixel layer mask, and the
// overlay jet's missile hits are handed to the ROM (through its "missile hit"
// byte) so explosions, sound and scoring stay exactly the original ones.
//
// When the ROM pilot crashes while the other player is still flying, the
// ROM's death is cancelled and the roles swap: the ROM jet moves to the
// survivor, and the crashed player explodes and later respawns as the overlay
// jet. The section only restarts when both players are down.
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace rr {

class Atari2600;
struct PlayerPort;

enum class CoopRules : int { Off = 0, Joint = 1, OwnIt = 2 };

// The jet drawn by the launcher (flown by the player who is not the ROM pilot).
struct CoopJet {
    float x = 69.0f;          // left edge in TIA pixels (0..159)
    float vx = 0.0f;
    bool alive = true;
    int explodeTimer = 0;     // frames left in the explosion animation
    int respawnTimer = 0;     // frames until the jet comes back
    int invulnerable = 0;     // frames of spawn protection (jet blinks)
    bool missile = false;
    float missileX = 0.0f, missileY = 0.0f;   // missileY is a frame row
    bool fireHeld = false;
};

// Plain data so it can be copied around the run-ahead rollback.
struct CoopState {
    CoopJet jet;                    // overlay jet, flown by player (1 - romPilot)
    int romPilot = 0;               // 0 = player 1 flies the ROM's jet, 1 = player 2
    int lives[2] = {3, 3};          // reserve lives (like the ROM's counter)
    bool out[2] = {false, false};   // no lives left
    uint32_t score[2] = {0, 0};
    uint32_t teamScore = 0;
    int pendingHit = -1;            // ROM block index to report as hit by the overlay jet
    int hitOwner = -1;              // player credited for the points of this frame
    bool running = false;           // ROM gameplay (not intro scroll / game over)
    bool parked = false;            // jets shown waiting for take-off
    bool gameOver = false;
    uint64_t frame = 0;
};

class Coop {
public:
    void setRules(CoopRules r) { rules_ = r; }
    CoopRules rules() const { return rules_; }
    bool active() const { return rules_ != CoopRules::Off; }

    void attach(Atari2600& vcs);          // installs the ROM hooks / line tags
    void reset();                         // new game
    void afterStateLoad();                // overlay jet re-enters safely after F8

    // Routes this frame's input: the ROM pilot's controls go to the console
    // port, and both players share the scroll speed.
    void preFrame(PlayerPort& romPort, const PlayerPort& p1, const PlayerPort& p2);
    void postFrame(Atari2600& vcs);       // simulate the overlay jet on the new frame
    // Draws the overlay jet (and recolours the ROM jet when player 2 flies it).
    void draw(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0, const Atari2600& vcs,
              const std::array<uint32_t, 128>& palette) const;

    int overlayPilot() const { return 1 - state.romPilot; }
    CoopState state;

private:
    void captureSprite(const Atari2600& vcs);
    void overlayCrash(Atari2600& vcs);
    void playerDown(int player);
    void respawnNear(const Atari2600& vcs, int protectFrames);
    void parkSymmetric(Atari2600& vcs);
    bool overlayFlying() const;
    void swapOnRomDeath(Atari2600& vcs);  // cancel the ROM's death, survivor takes over
    void addLife(int player);

    CoopRules rules_ = CoopRules::Off;
    bool up_ = false, down_ = false, left_ = false, right_ = false, fire_ = false;
    bool romLeftRight_ = false;
    // Jet sprite captured from the ROM's own jet (rows of an 8-pixel mask).
    std::array<uint8_t, 24> sprite_{};
    int spriteH_ = 0;
    int spriteW_ = 7;
    int p2Slot_ = -1;                     // overlay jet's fixed take-off / respawn X
    int jetTop_ = 183;                    // first frame row of the jet
};

} // namespace rr

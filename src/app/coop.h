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
    float x = 69.0f;          // left edge in TIA pixels (0..159), in steps of 1/256 like the ROM
    float vx = 0.0f;
    int speed = 0;            // sideways speed in 1/256 pixel per frame (same ramp as the ROM jet)
    int dir = 0;              // stick direction this frame (-1 left, 0, 1 right)
    int bank = 0;             // shape shown: direction of the previous frame, like the ROM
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
    // Rivals: river scrolled while each player was flying (sum of the ROM's
    // scroll speed per frame), and the result once the game is over.
    uint32_t dist[2] = {0, 0};
    uint32_t teamDist = 0;          // Team: river scrolled while anyone was flying
    int winner = -1;                // -1 none yet, 0 / 1 = player, 2 = draw
    // Rivals: each player has their own fuel. The ROM's tank belongs to the ROM
    // pilot; this is the overlay pilot's tank (same units as the ROM: hi, lo).
    uint16_t ovFuel = 0xFFFF;
    uint16_t burn = 0x20;           // fuel used per frame, measured from the ROM's tank
    uint16_t lastRomFuel = 0;
    int pendingHit = -1;           // ROM block index to report as hit by the overlay jet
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
    // Status bar: the port's own (default) or the game's original one.
    void setClassicBar(bool on) { classicBar_ = on; }
    bool classicBar() const { return classicBar_; }
    // One-player game (no co-op): the port's bar shows that player's info.
    void setSoloBar(bool on) { solo_ = on; }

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
    void moveOverlay();
    void rivalsFuel(Atari2600& vcs);
    void drawStatusBar(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0, const Atari2600& vcs,
                       const std::array<uint32_t, 128>& palette) const;

public:
    // A jet shape captured from the ROM's own jet: rows of an 8-pixel mask,
    // its first frame row and its X offset from the level jet's left edge.
    struct Shape {
        std::array<uint8_t, 24> rows{};
        int h = 0, w = 0, top = 0, dx = 0;
    };

private:
    // The overlay jet's shape for a bank direction (-1 left, 0 level, 1 right).
    Shape shapeFor(int bank) const;

    void soloFrame(const Atari2600& vcs);

    CoopRules rules_ = CoopRules::Off;
    bool classicBar_ = false;
    bool solo_ = false;
    bool soloOver_ = false;
    bool up_ = false, down_ = false, left_ = false, right_ = false, fire_ = false;
    int romDir_ = 0;                      // ROM pilot's stick this frame
    int romDirPrev_ = 0;                  // ... and last frame (the frame shows that one)
    int romXPrev_ = 76;                   // ROM jet X at the start of this frame
    Shape level_, bankRight_;             // captured from the ROM's jet
    int p2Slot_ = -1;                     // overlay jet's fixed take-off / respawn X
    int jetTop_ = 183;                    // first frame row of the level jet
};

} // namespace rr

// SPDX-License-Identifier: MIT
#include "coop.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/atari2600.h"
#include "game_session.h"

namespace rr {

namespace {
// River Raid memory use (facts about the ROM, see docs/TECHNICAL.md).
constexpr uint8_t kBlockTag = 0xDE;    // kernel block counter while drawing
constexpr uint8_t kHitIdx = 0xE2;      // block index hit by the missile ($FF = none)
constexpr uint8_t kPFCrash = 0xE4;     // jet crashed into the river bank ($FF = no)
constexpr uint8_t kCollided = 0xE8;    // block index the jet collided with ($FF = none)
constexpr uint8_t kShapeList = 0xA0;   // per-block object id
constexpr uint8_t kPlayerX = 0xB3;
constexpr uint8_t kPlayerXFrac = 0xB4;  // sideways sub-pixel position
constexpr uint8_t kScrollSpeed = 0xB5;  // river scroll (Y) speed
constexpr uint8_t kFuelHi = 0xB7, kFuelLo = 0xB8;
constexpr uint8_t kLivesPtr = 0xC0;    // lives digit pointer (digits are 8 bytes apart)
constexpr uint8_t kGameMode = 0xC6;    // 0 running, $FF game over, else intro / explosion
constexpr uint8_t kScorePtr = 0xCD;    // 6 digit pointers (lo, hi)
constexpr uint8_t kPlayerColor = 0xEF;
constexpr uint8_t kSoundId = 0xF8, kSoundCnt = 0xF9, kExplodeSound = 0xFA;
constexpr uint8_t kDigitSpace = 0x58;  // blank digit

// ROM addresses (4K offsets) where the hooks run, before the instruction executes.
constexpr uint16_t kPcEnemyCheck = 0x05F3;  // reads kCollided after the kernel
constexpr uint16_t kPcBankCheck = 0x062D;   // reads kPFCrash
constexpr uint16_t kPcLivesDec = 0x05AB;    // takes a life when a new jet scrolls in
constexpr uint16_t kPcHitCheck = 0x06B3;    // reads kHitIdx

constexpr int kIdPlane = 4, kIdBridge = 8, kIdHouse = 9, kIdFuel = 10;
constexpr int kBlocks = 6;
constexpr int kHudTop = 201;           // first frame row of the status bar
constexpr int kJetWidth = 8;
constexpr int kMissileSpeed = 6;       // rows per frame, same as the ROM's missile
constexpr int kMissileLen = 6;
constexpr int kMaxLives = 8;

// Sideways motion of the ROM's jet, measured frame by frame: the speed grows by
// 8/256 pixel each frame up to 1 pixel per frame; releasing the stick stops at once.
constexpr int kSideAccel = 8, kSideMax = 256;
constexpr uint16_t kFuelFull = 0xFFFF;

// RGBA (R in the low byte), our own colours.
constexpr uint32_t kP1Color = 0xFF42E6F7u;     // yellow (247, 230, 66)
constexpr uint32_t kP2Color = 0xFF14FF39u;     // fluorescent green (57, 255, 20)
constexpr uint32_t kFireA = 0xFF28A0FFu;       // orange
constexpr uint32_t kFireB = 0xFF5AF0FFu;       // yellow
constexpr uint32_t kHudBlack = 0xFF000000u;
constexpr uint32_t kHudDark = 0xFF3A3A3Au;
constexpr uint32_t kHudLight = 0xFFE0E0E0u;
constexpr uint32_t kHudLow = 0xFF2828E0u;      // red

// Our own 3x5 pixel font for the Rivals status bar (rows top to bottom, 3 bits, MSB left).
struct Glyph { char c; uint8_t rows[5]; };
constexpr Glyph kFont[] = {
    {'0', {7, 5, 5, 5, 7}}, {'1', {2, 6, 2, 2, 7}}, {'2', {7, 1, 7, 4, 7}}, {'3', {7, 1, 7, 1, 7}},
    {'4', {5, 5, 7, 1, 1}}, {'5', {7, 4, 7, 1, 7}}, {'6', {7, 4, 7, 5, 7}}, {'7', {7, 1, 1, 1, 1}},
    {'8', {7, 5, 7, 5, 7}}, {'9', {7, 5, 7, 1, 7}}, {'D', {6, 5, 5, 5, 6}}, {'I', {7, 2, 2, 2, 7}},
    {'S', {7, 4, 7, 1, 7}}, {'T', {7, 2, 2, 2, 2}}, {'O', {7, 5, 5, 5, 7}}, {'U', {5, 5, 5, 5, 7}},
};
// Our own small jet icon for the lives (5 pixels wide).
constexpr uint8_t kLifeIcon[] = {0x04, 0x04, 0x0E, 0x1F, 0x04, 0x0E};

Coop::Shape mirrored(const Coop::Shape& s) {
    Coop::Shape m = s;
    for (int r = 0; r < s.h; ++r) {
        uint8_t bits = 0;
        for (int c = 0; c < s.w; ++c)
            if (s.rows[size_t(r)] & (0x80 >> c)) bits |= uint8_t(0x80 >> (s.w - 1 - c));
        m.rows[size_t(r)] = bits;
    }
    return m;
}

uint32_t romScore(const Atari2600& m) {
    uint32_t s = 0;
    for (int i = 0; i < 6; ++i) {
        const uint8_t lo = m.ram(uint8_t(kScorePtr + 2 * i));
        s = s * 10 + (lo < 0x50 ? lo / 8 : (lo == 0x50 ? 9 : 0));
    }
    return s;
}

// Fallback silhouette until the ROM's jet has been seen (our own drawing).
constexpr uint8_t kFallbackJet[] = {0x10, 0x10, 0x38, 0x38, 0x7C, 0xFE, 0xFE, 0x92, 0x10, 0x38, 0x7C, 0x54};
} // namespace

// ---------------------------------------------------------------------------
// ROM hooks
// ---------------------------------------------------------------------------
void Coop::attach(Atari2600& vcs) {
    vcs.setLineTagAddress(kBlockTag);

    // Overlay jet's missile hit -> the ROM explodes the object and scores it.
    vcs.addHook(kPcHitCheck, [this](Atari2600& m) {
        if (!active()) return;
        if (state.pendingHit >= 0 && (m.ram(kHitIdx) & 0x80)) {
            m.setRam(kHitIdx, uint8_t(state.pendingHit));
            state.hitOwner = overlayPilot();
        }
        state.pendingHit = -1;  // a stale hit could point at another object later
    });

    // ROM jet hit an enemy or bridge while the other player still flies:
    // the enemy still explodes (and scores) but the section goes on.
    vcs.addHook(kPcEnemyCheck, [this](Atari2600& m) {
        if (!active() || !state.running) return;
        const uint8_t b = m.ram(kCollided);
        if (b & 0x80 || b >= kBlocks) return;
        const int id = m.ram(uint8_t(kShapeList + b));
        if (id < kIdPlane || id > kIdBridge || !overlayFlying()) return;  // fuel/explosions: ROM
        const int dying = state.romPilot;
        swapOnRomDeath(m);
        m.setRam(kCollided, 0xFF);
        if (m.ram(kHitIdx) & 0x80) {
            m.setRam(kHitIdx, b);
            state.hitOwner = dying;
        }
    });

    // ROM jet hit the river bank while the other player still flies.
    vcs.addHook(kPcBankCheck, [this](Atari2600& m) {
        if (!active() || !state.running) return;
        if ((m.ram(kPFCrash) & 0x80) || !overlayFlying()) return;
        swapOnRomDeath(m);
        m.setRam(kPFCrash, 0xFF);
    });

    // Both players were down and a new jet scrolls in: the ROM takes a life
    // from its counter here. Point it at the pilot who continues (or at 0 for
    // game over when nobody has lives left).
    vcs.addHook(kPcLivesDec, [this](Atari2600& m) {
        if (!active()) return;
        if (state.out[state.romPilot] && !state.out[overlayPilot()]) state.romPilot = overlayPilot();
        const int p = state.romPilot;
        if (state.out[p]) { m.setRam(kLivesPtr, 0); return; }        // -> game over
        m.setRam(kLivesPtr, uint8_t(std::min(state.lives[p] + 1, 9) * 8));  // ROM subtracts 1
    });
}

bool Coop::overlayFlying() const {
    return state.jet.alive && !state.out[overlayPilot()];
}

void Coop::playerDown(int p) {
    if (state.lives[p] > 0) --state.lives[p];
    else state.out[p] = true;
}

void Coop::addLife(int p) {
    if (!state.out[p]) state.lives[p] = std::min(state.lives[p] + 1, kMaxLives);
}

void Coop::swapOnRomDeath(Atari2600& m) {
    const int dying = state.romPilot;
    CoopJet& j = state.jet;
    const int romLeft = int(m.ram(kPlayerX)) + 1;   // the ROM draws its jet 1 px right of X
    // The survivor takes over the ROM's jet where they were flying.
    m.setRam(kPlayerX, uint8_t(std::clamp(int(std::floor(j.x)) - 1, 0, 255)));
    m.setRam(kPlayerXFrac, 0);
    if (rules_ == CoopRules::OwnIt) {
        // Rivals: the survivor brings their own fuel into the ROM's tank.
        m.setRam(kFuelHi, uint8_t(state.ovFuel >> 8));
        m.setRam(kFuelLo, uint8_t(state.ovFuel & 0xFF));
        state.lastRomFuel = state.ovFuel;
    }
    state.romPilot = 1 - dying;
    // The crashed player becomes the overlay jet, exploding where they crashed.
    j.x = float(romLeft);
    j.vx = 0;
    j.speed = j.dir = j.bank = 0;
    j.alive = false;
    j.missile = false;
    j.invulnerable = 0;
    j.explodeTimer = 48;
    j.respawnTimer = 150;
    playerDown(dying);
    if (m.ram(kExplodeSound) < 23) m.setRam(kExplodeSound, 23);
}

// ---------------------------------------------------------------------------
void Coop::reset() {
    state = CoopState{};
}

void Coop::afterStateLoad() {
    state.pendingHit = -1;
    state.hitOwner = -1;
    state.jet.missile = false;
    state.jet.invulnerable = 120;
    state.running = false;  // re-synchronised (and repositioned) on the next frame
}

void Coop::preFrame(PlayerPort& romPort, const PlayerPort& p1, const PlayerPort& p2) {
    const PlayerPort& romIn = state.romPilot == 0 ? p1 : p2;
    const PlayerPort& ovIn = state.romPilot == 0 ? p2 : p1;
    up_ = ovIn.up; down_ = ovIn.down; left_ = ovIn.left; right_ = ovIn.right; fire_ = ovIn.fire;
    romDir_ = (romIn.right && !romIn.left) ? 1 : (romIn.left && !romIn.right) ? -1 : 0;
    romPort = romIn;
    if (!state.running) {
        // Before take-off the ROM waits for any joystick input: either player starts it.
        romPort.up |= ovIn.up; romPort.down |= ovIn.down; romPort.fire |= ovIn.fire;
        return;
    }
    if (!overlayFlying()) return;
    // Shared scroll speed: anyone can accelerate; slow down only if nobody accelerates.
    const bool up = romIn.up || ovIn.up;
    const bool down = (romIn.down || ovIn.down) && !up;
    romPort.up = up;
    romPort.down = down;
}

void Coop::captureSprite(const Atari2600& vcs) {
    // The frame shows the shape for last frame's stick: level when it was
    // centred, banked (right, or mirrored for left) when it was held.
    const Tia& t = vcs.tia;
    int top = -1, bottom = -1, minX = 160, maxX = -1, count = 0;
    // Play area only: the status bar below also uses player 0 (fuel gauge).
    for (int y = 140; y < std::min(t.frameLines, kHudTop); ++y)
        for (int x = 0; x < Tia::kWidth; ++x)
            if (t.frameLayers[y * Tia::kWidth + x] & L_P0) {
                if (top < 0) top = y;
                bottom = y;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                ++count;
            }
    Shape s;
    s.h = bottom - top + 1;
    s.w = maxX - minX + 1;
    s.top = top;
    if (top < 0 || count < 20 || s.h < 8 || s.h > int(s.rows.size()) || s.w < 4 || s.w > kJetWidth) return;
    bool symmetric = true;
    for (int r = 0; r < s.h; ++r) {
        uint8_t bits = 0;
        for (int c = 0; c < kJetWidth; ++c)
            if (minX + c < Tia::kWidth && (t.frameLayers[(top + r) * Tia::kWidth + minX + c] & L_P0))
                bits |= uint8_t(0x80 >> c);
        s.rows[size_t(r)] = bits;
        for (int c = 0; c < s.w; ++c)
            if (bool(bits & (0x80 >> c)) != bool(bits & (0x80 >> (s.w - 1 - c)))) symmetric = false;
    }
    if (romDirPrev_ == 0) {
        // Level jet. While the game scrolls in it can be clipped: keep the complete (tallest) shape.
        if (!symmetric || s.h < level_.h) return;
        s.dx = 0;
        level_ = s;
        jetTop_ = top;
    } else {
        // Banked jet, only while flying (never an explosion or the intro).
        if (symmetric || vcs.ram(kGameMode) != 0 || s.h < bankRight_.h) return;
        s.dx = minX - (romXPrev_ + 1);   // offset from the level jet's left edge
        if (s.dx < -3 || s.dx > 3) return;
        bankRight_ = romDirPrev_ > 0 ? s : mirrored(s);
    }
}

Coop::Shape Coop::shapeFor(int bank) const {
    if (bank != 0 && bankRight_.h > 0) return bank > 0 ? bankRight_ : mirrored(bankRight_);
    if (level_.h > 0) return level_;
    Shape s;  // until the ROM's jet has been seen
    s.h = int(sizeof(kFallbackJet));
    s.w = 7;
    s.top = jetTop_;
    for (int r = 0; r < s.h; ++r) s.rows[size_t(r)] = kFallbackJet[r];
    return s;
}

void Coop::moveOverlay() {
    // Same sideways motion as the ROM's jet (measured): the first frame of a
    // press moves one pixel, then the speed ramps up; releasing stops at once.
    CoopJet& j = state.jet;
    const int dir = (right_ && !left_) ? 1 : (left_ && !right_) ? -1 : 0;
    j.bank = j.dir;  // the ROM shows the shape for last frame's stick
    if (dir == 0) {
        j.speed = 0;
        j.x = std::floor(j.x);
    } else if (dir != j.dir) {
        j.speed = kSideAccel;
        j.x += dir > 0 ? (256.0f + 7.0f) / 256.0f : -float(kSideAccel) / 256.0f;
    } else {
        j.speed = std::min(j.speed + kSideAccel, kSideMax);
        j.x += float(dir * j.speed) / 256.0f;
    }
    j.dir = dir;
    j.x = std::clamp(j.x, 0.0f, float(Tia::kWidth - kJetWidth));
}

void Coop::rivalsFuel(Atari2600& vcs) {
    // Each player has their own tank: the ROM pilot uses the ROM's, the other
    // one burns at the rate measured from it.
    if (!overlayFlying()) return;
    const uint16_t rom = uint16_t(vcs.ram(kFuelHi) << 8 | vcs.ram(kFuelLo));
    if (rom < state.burn) {
        // The ROM pilot runs dry next frame while the other still flies: like a
        // crash, the survivor takes over the ROM's jet (and brings their fuel).
        swapOnRomDeath(vcs);
        return;
    }
    if (state.ovFuel < state.burn) {
        overlayCrash(vcs);
        return;
    }
    state.ovFuel = uint16_t(state.ovFuel - state.burn);
}

void Coop::parkSymmetric(Atari2600& vcs) {
    // Before take-off both jets sit side by side, centred on the river.
    const Tia& t = vcs.tia;
    const int row = jetTop_ + level_.h / 2;
    if (row <= 0 || row >= t.frameLines) return;
    const int start = std::clamp(int(vcs.ram(kPlayerX)) + 4, 0, Tia::kWidth - 1);
    auto bank = [&](int x) { return (t.frameLayers[row * Tia::kWidth + x] & L_PF) != 0; };
    if (bank(start)) return;
    int l = start, r = start;
    while (l > 8 && !bank(l - 1)) --l;
    while (r < Tia::kWidth - 1 && !bank(r + 1)) ++r;
    const int w = level_.h ? level_.w : 7;
    const int gap = 4;
    const int centre2 = l + r + 1;                    // twice the river centre
    const int leftJet = (centre2 - gap) / 2 - w;
    const int rightJet = (centre2 + gap + 1) / 2;
    if (leftJet < l || rightJet + w - 1 > r) return;  // too narrow: keep the defaults
    // Player 1 always takes the left slot and player 2 the right one.
    const int romX = state.romPilot == 0 ? leftJet : rightJet;
    const int ovX = state.romPilot == 0 ? rightJet : leftJet;
    vcs.setRam(kPlayerX, uint8_t(romX - 1));          // the ROM draws its jet 1 px right of X
    p2Slot_ = ovX;
    CoopJet& j = state.jet;
    j.x = float(ovX);
    j.vx = 0;
    j.speed = j.dir = j.bank = 0;
    j.missile = false;
    j.explodeTimer = 0;
    j.respawnTimer = 0;
    j.alive = !state.out[overlayPilot()];
    j.invulnerable = 0;
}

void Coop::respawnNear(const Atari2600& vcs, int protectFrames) {
    CoopJet& j = state.jet;
    const Tia& t = vcs.tia;
    // Left edge of the ROM's jet on screen: use the drawn sprite when visible,
    // otherwise the ROM's X (which is one pixel left of the drawn jet).
    int p1 = int(vcs.ram(kPlayerX)) + 1;
    for (int x = 0; x < Tia::kWidth; ++x)
        if (jetTop_ + 6 < t.frameLines && (t.frameLayers[(jetTop_ + 6) * Tia::kWidth + x] & L_P0)) {
            int minX = x;
            for (int r = 0; r < 14 && jetTop_ + r < t.frameLines; ++r)
                for (int c = std::max(0, x - 8); c <= x; ++c)
                    if (t.frameLayers[(jetTop_ + r) * Tia::kWidth + c] & L_P0) minX = std::min(minX, c);
            p1 = minX;
            break;
        }
    auto freeAt = [&](int x) {
        if (x < 0 || x + kJetWidth > Tia::kWidth) return false;
        for (int r = -2; r < 16; ++r) {
            const int row = jetTop_ + r;
            if (row < 0 || row >= t.frameLines) continue;
            for (int c = -1; c <= kJetWidth; ++c) {
                const int px = std::clamp(x + c, 0, Tia::kWidth - 1);
                if (t.frameLayers[row * Tia::kWidth + px] & (L_PF | L_P1 | L_P0)) return false;
            }
        }
        return true;
    };
    // The fixed slot (from the take-off position) when it is clear; otherwise
    // the nearest clear spot beside the ROM jet (islands, narrow river).
    int spawn = p1;
    if (p2Slot_ >= 0 && freeAt(p2Slot_)) spawn = p2Slot_;
    else
        for (int dx : {12, 10, -12, -10, 16, -16, 24, -24})
            if (freeAt(p1 + dx)) { spawn = p1 + dx; break; }
    j.x = std::clamp(float(spawn), 0.0f, float(Tia::kWidth - kJetWidth));
    j.vx = 0;
    j.speed = j.dir = j.bank = 0;
    state.ovFuel = kFuelFull;   // a new jet comes with a full tank
    j.missile = false;
    j.explodeTimer = 0;
    j.respawnTimer = 0;
    j.alive = !state.out[overlayPilot()];
    j.invulnerable = protectFrames;
}

void Coop::overlayCrash(Atari2600& vcs) {
    CoopJet& j = state.jet;
    j.alive = false;
    j.missile = false;
    j.explodeTimer = 48;
    j.respawnTimer = 150;
    playerDown(overlayPilot());
    if (vcs.ram(kExplodeSound) < 23) vcs.setRam(kExplodeSound, 23);  // ROM's explosion noise
}

// ---------------------------------------------------------------------------
void Coop::soloFrame(const Atari2600& vcs) {
    // One-player game: only the distance flown is tracked (reset on a new game).
    const uint8_t mode = vcs.ram(kGameMode);
    if (mode == 0xFF) soloOver_ = true;
    else if (soloOver_) { soloOver_ = false; state.teamDist = 0; }
    if (mode == 0) state.teamDist += vcs.ram(kScrollSpeed);
}

void Coop::postFrame(Atari2600& vcs) {
    if (!active()) {
        if (solo_) soloFrame(vcs);
        return;
    }
    // Whatever path this frame takes, the next frame is drawn from this X and this stick.
    struct AtEnd {
        Coop& c;
        Atari2600& m;
        ~AtEnd() { c.romXPrev_ = m.ram(kPlayerX); c.romDirPrev_ = c.romDir_; }
    } atEnd{*this, vcs};
    ++state.frame;
    const Tia& t = vcs.tia;
    CoopJet& j = state.jet;

    // --- game flow -------------------------------------------------------
    const uint8_t mode = vcs.ram(kGameMode);
    if (mode == 0xFF) {
        if (!state.gameOver && rules_ == CoopRules::OwnIt) {
            // Rivals: whoever got further wins; same distance -> higher score.
            const auto& d = state.dist;
            const auto& s = state.score;
            state.winner = d[0] != d[1] ? (d[0] > d[1] ? 0 : 1)
                         : s[0] != s[1] ? (s[0] > s[1] ? 0 : 1) : 2;
        }
        state.gameOver = true;
    } else if (state.gameOver) {
        reset();  // a new game started
    }

    // --- scoring: points earned this frame go to whoever caused them ------
    const uint32_t team = romScore(vcs);
    if (team > state.teamScore) {
        const int owner = state.hitOwner >= 0 ? state.hitOwner : state.romPilot;
        const uint32_t before = state.score[owner];
        state.score[owner] += team - state.teamScore;
        if (rules_ == CoopRules::OwnIt && state.score[owner] / 10000 > before / 10000) addLife(owner);
        if (rules_ == CoopRules::Joint && team / 10000 > state.teamScore / 10000) { addLife(0); addLife(1); }
    } else if (team < state.teamScore) {
        state.score[0] = team;  // score went back (load / reset): resync
        state.score[1] = 0;
    }
    state.teamScore = team;
    state.hitOwner = -1;

    const bool running = mode == 0;
    if (state.running && !running && mode != 0xFF) {
        // The ROM's jet went down for real (nobody else flying, or out of fuel,
        // which is shared): the section restarts.
        playerDown(state.romPilot);
        if (j.alive) {           // out of fuel: the overlay jet goes down too
            j.alive = false;
            j.explodeTimer = 48;
            playerDown(overlayPilot());
        }
        j.respawnTimer = 0;
    }
    captureSprite(vcs);
    // New jet after a restart: take off from the parked (symmetric) position.
    if (running && !state.running && !state.parked) respawnNear(vcs, 90);
    state.running = running;
    if (running) {
        // Distance: the river scrolled while each player was in the air.
        const uint32_t step = vcs.ram(kScrollSpeed);
        state.teamDist += step;   // the ROM's jet is always in the air while running
        state.dist[state.romPilot] += step;
        if (overlayFlying()) state.dist[overlayPilot()] += step;
        // Fuel used per frame, measured from the ROM's tank while it drains.
        const uint16_t rom = uint16_t(vcs.ram(kFuelHi) << 8 | vcs.ram(kFuelLo));
        if (state.lastRomFuel > rom && state.lastRomFuel - rom <= 0x80) state.burn = uint16_t(state.lastRomFuel - rom);
        state.lastRomFuel = rom;
    }
    if (!running) {
        j.missile = false;
        if (j.explodeTimer > 0) --j.explodeTimer;
        // While the ROM shows the jet waiting for take-off, park the other jet beside it.
        int p0 = 0;
        for (int y = jetTop_; y < std::min(jetTop_ + 14, t.frameLines); ++y)
            for (int x = 0; x < Tia::kWidth; ++x) p0 += (t.frameLayers[y * Tia::kWidth + x] & L_P0) ? 1 : 0;
        if (state.out[state.romPilot] && !state.out[overlayPilot()]) state.romPilot = overlayPilot();
        state.parked = p0 >= 10 && !state.out[overlayPilot()] && mode != 0xFF;
        if (state.parked) {
            respawnNear(vcs, 0);   // fallback position (also when the river is narrow)
            parkSymmetric(vcs);
        }
        return;
    }
    state.parked = false;

    // The ROM shows the current pilot's reserve lives (overrides its own bonus logic).
    const int shown = state.lives[state.romPilot];
    vcs.setRam(kLivesPtr, shown > 0 ? uint8_t(std::min(shown, 9) * 8) : kDigitSpace);

    // --- overlay jet down: explosion, then respawn next to the ROM jet ----
    if (!j.alive) {
        if (j.explodeTimer > 0) --j.explodeTimer;
        if (j.respawnTimer > 0 && --j.respawnTimer == 0 && !state.out[overlayPilot()]) respawnNear(vcs, 120);
        return;
    }
    if (j.invulnerable > 0) --j.invulnerable;

    // --- fuel (Rivals: one tank per player) ------------------------------
    if (rules_ == CoopRules::OwnIt) {
        rivalsFuel(vcs);
        if (!j.alive) return;
    }

    // --- movement --------------------------------------------------------
    moveOverlay();

    const int playTop = [&] {
        for (int y = 0; y < t.frameLines; ++y)
            if (!(t.frameLayers[y * Tia::kWidth + 80] & L_BLANK)) return y;
        return 16;
    }();
    auto layerAt = [&](int x, int y) -> uint8_t {
        if (x < 0 || x >= Tia::kWidth || y < 0 || y >= t.frameLines) return 0;
        return t.frameLayers[y * Tia::kWidth + x];
    };
    auto blockAt = [&](int y) -> int {
        const int b = (y >= 0 && y < Tia::kMaxLines) ? t.frameLineTag[y] : 0xFF;
        return b < kBlocks ? b : -1;
    };

    // --- missile ---------------------------------------------------------
    if (fire_ && !j.fireHeld && !j.missile) {
        j.missile = true;
        j.missileX = std::floor(j.x) + 3.0f;
        j.missileY = float(jetTop_ - 1);
    }
    j.fireHeld = fire_;
    if (j.missile) {
        const int mx = int(j.missileX);
        for (int s = 0; s < kMissileSpeed && j.missile; ++s) {
            j.missileY -= 1.0f;
            const int row = int(j.missileY);
            if (row < playTop) { j.missile = false; break; }
            const uint8_t l = layerAt(mx, row);
            if (l & L_P1) {
                const int b = blockAt(row);
                if (b >= 0) {
                    const int id = vcs.ram(uint8_t(kShapeList + b));
                    if (id >= kIdPlane && id != kIdHouse) state.pendingHit = b;  // houses are scenery
                }
                j.missile = false;
            } else if (l & L_PF) {
                j.missile = false;  // hit the river bank
            }
        }
    }

    // --- overlay jet collisions ------------------------------------------
    const Shape shape = shapeFor(j.bank);   // the shape on screen, as the hardware would test it
    const int ix = int(std::floor(j.x)) + shape.dx;
    bool refuel = false;
    for (int r = 0; r < shape.h; ++r)
        for (int c = 0; c < kJetWidth; ++c) {
            if (!(shape.rows[size_t(r)] & (0x80 >> c))) continue;
            const int row = shape.top + r;
            const uint8_t l = layerAt(ix + c, row);
            if (l & L_P1) {
                const int b = blockAt(row);
                const int id = b >= 0 ? vcs.ram(uint8_t(kShapeList + b)) : 0;
                if (id == kIdFuel) refuel = true;
                else if (id >= kIdPlane && id <= kIdBridge && j.invulnerable == 0) {
                    state.pendingHit = b;   // the enemy (or bridge) explodes too
                    overlayCrash(vcs);
                    return;
                }
            } else if ((l & L_PF) && j.invulnerable == 0) {
                overlayCrash(vcs);
                return;
            }
        }
    if (refuel) {
        // Same rate as the ROM: one fuel step per frame, sound 4 (3 when full).
        // Team shares the ROM's tank; in Rivals the overlay pilot fills their own.
        uint8_t sound = 4;
        if (rules_ == CoopRules::OwnIt) {
            if ((state.ovFuel >> 8) == 0xFF) { state.ovFuel = kFuelFull; sound = 3; }
            else state.ovFuel = uint16_t(state.ovFuel + 0x100);
        } else {
            const uint8_t hi = vcs.ram(kFuelHi);
            if (hi == 0xFF) { vcs.setRam(kFuelLo, 0xFF); sound = 3; }
            else vcs.setRam(kFuelHi, uint8_t(hi + 1));
        }
        if (vcs.ram(kSoundId) != sound) { vcs.setRam(kSoundId, sound); vcs.setRam(kSoundCnt, 8); }
    }
}

// ---------------------------------------------------------------------------
void Coop::draw(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0, const Atari2600& vcs,
                const std::array<uint32_t, 128>& palette) const {
    if (!active()) {
        if (solo_ && !classicBar_) drawStatusBar(rgba, w, h, ext, y0, vcs, palette);
        return;
    }
    const Tia& t = vcs.tia;
    auto put = [&](int fx, int row, uint32_t c) {
        const int px = ext + fx, py = row - y0;
        if (px >= 0 && px < w && py >= 0 && py < h) rgba[size_t(py) * w + px] = c;
    };
    if (!classicBar_) drawStatusBar(rgba, w, h, ext, y0, vcs, palette);
    const uint32_t p1Color = palette[vcs.ram(kPlayerColor) >> 1];
    const uint32_t colorOf[2] = {p1Color, kP2Color};

    // Player 2 flying the ROM's jet: paint it in player 2's colour.
    if (state.romPilot == 1)
        for (int row = 0; row < std::min(t.frameLines, kHudTop); ++row)
            for (int x = 0; x < Tia::kWidth; ++x)
                if (t.frameLayers[row * Tia::kWidth + x] & (L_P0 | L_M0)) put(x, row, kP2Color);

    if (!(state.running || state.parked || state.jet.explodeTimer > 0)) return;
    const CoopJet& j = state.jet;
    const uint32_t col = colorOf[overlayPilot()];
    const Shape shape = shapeFor(state.running ? j.bank : 0);
    const int sh = shape.h;
    const int ix = int(std::floor(j.x));

    if (j.alive && (state.running || state.parked)) {
        const bool blink = j.invulnerable > 0 && ((j.invulnerable / 4) & 1);
        if (!blink)
            for (int r = 0; r < sh; ++r)
                for (int c = 0; c < kJetWidth; ++c)
                    if (shape.rows[size_t(r)] & (0x80 >> c)) put(ix + shape.dx + c, shape.top + r, col);
    } else if (j.explodeTimer > 0) {
        // Procedural debris burst (our own effect): a growing, flickering cloud.
        const int age = 48 - j.explodeTimer;
        const float radius = 2.0f + age * 0.18f;
        const int cx = ix + 3, cy = jetTop_ + sh / 2;
        for (int dy = -10; dy <= 10; ++dy)
            for (int dx = -8; dx <= 8; ++dx) {
                const float d = std::sqrt(float(dx * dx) * 2.0f + float(dy * dy));
                if (d > radius) continue;
                const uint32_t hsh = uint32_t((dx + 17) * 73856093) ^ uint32_t((dy + 17) * 19349663) ^ uint32_t((age / 3) * 83492791);
                if ((hsh >> 7) % 3 != 0) continue;
                put(cx + dx, cy + dy, ((hsh >> 3) & 1) ? kFireA : kFireB);
            }
    }
    if (j.missile)
        for (int k = 0; k < kMissileLen; ++k) put(int(j.missileX), int(j.missileY) + k, col);
}

// ---------------------------------------------------------------------------
// Co-op status bar, replacing the ROM's (which shows only the ROM pilot's fuel
// and lives). Rivals: each player's score, fuel and lives on their own side
// (player 1 left, player 2 right) and the distance flown in the middle.
// Team: the shared score and fuel in the middle, each player's lives on their side.
void Coop::drawStatusBar(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0, const Atari2600& vcs,
                         const std::array<uint32_t, 128>& palette) const {
    const Tia& t = vcs.tia;
    constexpr int kBarTop = kHudTop + 1;         // first row below the black separator
    const int last = std::min(y0 + h - 1, t.frameLines - 1);
    if (last < kBarTop + 30) return;
    auto put = [&](int fx, int row, uint32_t c) {
        const int px = ext + fx, py = row - y0;
        if (px >= 0 && px < w && py >= 0 && py < h) rgba[size_t(py) * w + px] = c;
    };
    // Background: the bar's own colour, across the widescreen extension too.
    // (column 20: clear of the HMOVE blank on the left and of the score digits)
    const uint32_t bar = palette[t.frameColor[kBarTop * Tia::kWidth + 20] >> 1];
    for (int row = kBarTop; row <= last; ++row)
        for (int fx = -ext; fx < Tia::kWidth + ext; ++fx) put(fx, row, bar);

    // Text in our 3x5 font, two rows per font row (the pixels are wide).
    auto text = [&](int x, int row, const char* s, uint32_t col) {
        for (; *s; ++s, x += 4) {
            const Glyph* g = nullptr;
            for (const Glyph& f : kFont)
                if (f.c == *s) g = &f;
            if (!g) continue;
            for (int r = 0; r < 5; ++r)
                for (int c = 0; c < 3; ++c)
                    if (g->rows[r] & (4 >> c)) { put(x + c, row + 2 * r, col); put(x + c, row + 2 * r + 1, col); }
        }
    };
    auto centred = [&](int centre, int row, const char* s, uint32_t col) {
        const int len = int(std::strlen(s));
        text(centre - (len * 4 - 1) / 2, row, s, col);
    };

    const int rowScore = kBarTop + 2, rowGauge = kBarTop + 14, rowLives = kBarTop + 27;
    // Fuel gauge: outlined bar, filled in the given colour (red when low), half-tank mark.
    auto gauge = [&](int x0, int width, uint16_t fuel, uint32_t col) {
        for (int x = x0; x < x0 + width; ++x) { put(x, rowGauge, kHudBlack); put(x, rowGauge + 9, kHudBlack); }
        for (int r = 1; r < 9; ++r) { put(x0, rowGauge + r, kHudBlack); put(x0 + width - 1, rowGauge + r, kHudBlack); }
        const int inner = width - 2;
        const int fill = (int(fuel) * inner + 0x8000) / 0x10000;
        const uint32_t fillCol = fuel < 0x4000 ? kHudLow : col;
        for (int r = 1; r < 9; ++r)
            for (int c = 0; c < inner; ++c) put(x0 + 1 + c, rowGauge + r, c < fill ? fillCol : kHudDark);
        for (int r : {1, 2, 7, 8}) put(x0 + width / 2, rowGauge + r, kHudBlack);
    };
    // Lives: small jets in the player's colour, or OUT.
    const uint32_t colorOf[2] = {kP1Color, kP2Color};
    auto lives = [&](int p, int centre) {
        if (state.out[p]) {
            centred(centre, rowLives, "OUT", kHudLight);
            return;
        }
        const int n = std::min(state.lives[p], 6);
        const int start = centre - (n * 7 - 2) / 2;
        for (int i = 0; i < n; ++i)
            for (int r = 0; r < int(sizeof(kLifeIcon)); ++r)
                for (int c = 0; c < 5; ++c)
                    if (kLifeIcon[r] & (0x10 >> c)) put(start + i * 7 + c, rowLives + 1 + r, colorOf[p]);
    };
    const uint16_t romFuel = uint16_t(vcs.ram(kFuelHi) << 8 | vcs.ram(kFuelLo));
    char buf[16];

    if (!active()) {
        // One player: score, fuel and distance in the middle, lives on the left.
        std::snprintf(buf, sizeof(buf), "%06u", std::min(romScore(vcs), 999999u));
        centred(80, rowScore, buf, kHudLight);
        gauge(40, 80, romFuel, kHudLight);
        std::snprintf(buf, sizeof(buf), "%u", std::min(state.teamDist / 16, 99999u));
        centred(80, rowLives, buf, kHudLight);
        const uint8_t ptr = vcs.ram(kLivesPtr);   // the ROM's lives digit (digit * 8, or blank)
        const int n = ptr <= 9 * 8 ? std::min(ptr / 8, 6) : 0;
        const int start = 24 - (n * 7 - 2) / 2;
        for (int i = 0; i < n; ++i)
            for (int r = 0; r < int(sizeof(kLifeIcon)); ++r)
                for (int c = 0; c < 5; ++c)
                    if (kLifeIcon[r] & (0x10 >> c)) put(start + i * 7 + c, rowLives + 1 + r, kP1Color);
        return;
    }

    if (rules_ != CoopRules::OwnIt) {
        // Team: one score and one tank in the middle (shared), each player's lives on their side.
        std::snprintf(buf, sizeof(buf), "%06u", std::min(state.teamScore, 999999u));
        centred(80, rowScore, buf, kHudLight);
        gauge(40, 80, romFuel, kHudLight);
        std::snprintf(buf, sizeof(buf), "%u", std::min(state.teamDist / 16, 99999u));
        centred(80, rowLives, buf, kHudLight);
        lives(0, 24);
        lives(1, 136);
        return;
    }

    // Rivals: everything per player, player 1 left and player 2 right.
    for (int p = 0; p < 2; ++p) {
        const int x0 = p == 0 ? 6 : 106, width = 48, centre = x0 + width / 2;
        std::snprintf(buf, sizeof(buf), "%06u", std::min(state.score[p], 999999u));
        centred(centre, rowScore, buf, colorOf[p]);
        gauge(x0, width, state.out[p] ? 0 : (p == state.romPilot ? romFuel : state.ovFuel), colorOf[p]);
        lives(p, centre);
    }
    // Middle: distance flown by each player.
    centred(80, rowScore, "DIST", kHudLight);
    for (int p = 0; p < 2; ++p) {
        std::snprintf(buf, sizeof(buf), "%u", std::min(state.dist[p] / 16, 99999u));
        centred(80, p == 0 ? rowGauge : rowLives, buf, colorOf[p]);
    }
}

} // namespace rr

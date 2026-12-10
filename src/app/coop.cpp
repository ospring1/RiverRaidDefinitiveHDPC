// SPDX-License-Identifier: MIT
#include "coop.h"

#include <algorithm>
#include <cmath>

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

// RGBA (R in the low byte), our own colours.
constexpr uint32_t kP2Color = 0xFF14FF39u;     // fluorescent green (57, 255, 20)
constexpr uint32_t kFireA = 0xFF28A0FFu;       // orange
constexpr uint32_t kFireB = 0xFF5AF0FFu;       // yellow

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
    m.setRam(kPlayerX, uint8_t(std::clamp(int(std::lround(j.x)) - 1, 0, 255)));
    state.romPilot = 1 - dying;
    // The crashed player becomes the overlay jet, exploding where they crashed.
    j.x = float(romLeft);
    j.vx = 0;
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
    romLeftRight_ = romIn.left || romIn.right;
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
    if (romLeftRight_) return;  // only the level (not banking) shape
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
    const int h = bottom - top + 1;
    if (top < 0 || count < 20 || h < 8 || h > int(sprite_.size()) || maxX - minX >= kJetWidth) return;
    // While the game scrolls in, the jet can be clipped: keep the tallest (complete) shape.
    if (h <= spriteH_) return;
    for (int r = 0; r < h; ++r) {
        uint8_t bits = 0;
        for (int c = 0; c < kJetWidth; ++c)
            if (minX + c < Tia::kWidth && (t.frameLayers[(top + r) * Tia::kWidth + minX + c] & L_P0))
                bits |= uint8_t(0x80 >> c);
        sprite_[size_t(r)] = bits;
    }
    spriteH_ = h;
    spriteW_ = maxX - minX + 1;
    jetTop_ = top;
}

void Coop::parkSymmetric(Atari2600& vcs) {
    // Before take-off both jets sit side by side, centred on the river.
    const Tia& t = vcs.tia;
    const int row = jetTop_ + spriteH_ / 2;
    if (row <= 0 || row >= t.frameLines) return;
    const int start = std::clamp(int(vcs.ram(kPlayerX)) + 4, 0, Tia::kWidth - 1);
    auto bank = [&](int x) { return (t.frameLayers[row * Tia::kWidth + x] & L_PF) != 0; };
    if (bank(start)) return;
    int l = start, r = start;
    while (l > 8 && !bank(l - 1)) --l;
    while (r < Tia::kWidth - 1 && !bank(r + 1)) ++r;
    const int w = spriteH_ ? spriteW_ : 7;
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
void Coop::postFrame(Atari2600& vcs) {
    if (!active()) return;
    ++state.frame;
    const Tia& t = vcs.tia;
    CoopJet& j = state.jet;

    // --- game flow -------------------------------------------------------
    const uint8_t mode = vcs.ram(kGameMode);
    if (mode == 0xFF) state.gameOver = true;
    else if (state.gameOver) reset();  // a new game started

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

    // --- movement --------------------------------------------------------
    constexpr float kAccel = 0.25f, kMaxSpeed = 1.6f;
    if (left_ && !right_) j.vx = std::max(j.vx - kAccel, -kMaxSpeed);
    else if (right_ && !left_) j.vx = std::min(j.vx + kAccel, kMaxSpeed);
    else j.vx = std::fabs(j.vx) < 0.1f ? 0.0f : j.vx * 0.6f;
    j.x = std::clamp(j.x + j.vx, 0.0f, float(Tia::kWidth - kJetWidth));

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
        j.missileX = j.x + 3.0f;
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
    const uint8_t* shape = spriteH_ ? sprite_.data() : kFallbackJet;
    const int h = spriteH_ ? spriteH_ : int(sizeof(kFallbackJet));
    const int ix = int(std::lround(j.x));
    bool refuel = false;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < kJetWidth; ++c) {
            if (!(shape[r] & (0x80 >> c))) continue;
            const int row = jetTop_ + r;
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
        const uint8_t hi = vcs.ram(kFuelHi);
        uint8_t sound = 4;
        if (hi == 0xFF) { vcs.setRam(kFuelLo, 0xFF); sound = 3; }
        else vcs.setRam(kFuelHi, uint8_t(hi + 1));
        if (vcs.ram(kSoundId) != sound) { vcs.setRam(kSoundId, sound); vcs.setRam(kSoundCnt, 8); }
    }
}

// ---------------------------------------------------------------------------
void Coop::draw(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0, const Atari2600& vcs,
                const std::array<uint32_t, 128>& palette) const {
    if (!active()) return;
    const Tia& t = vcs.tia;
    auto put = [&](int fx, int row, uint32_t c) {
        const int px = ext + fx, py = row - y0;
        if (px >= 0 && px < w && py >= 0 && py < h) rgba[size_t(py) * w + px] = c;
    };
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
    const uint8_t* shape = spriteH_ ? sprite_.data() : kFallbackJet;
    const int sh = spriteH_ ? spriteH_ : int(sizeof(kFallbackJet));
    const int ix = int(std::lround(j.x));

    if (j.alive && (state.running || state.parked)) {
        const bool blink = j.invulnerable > 0 && ((j.invulnerable / 4) & 1);
        if (!blink)
            for (int r = 0; r < sh; ++r)
                for (int c = 0; c < kJetWidth; ++c)
                    if (shape[r] & (0x80 >> c)) put(ix + c, jetTop_ + r, col);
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

} // namespace rr

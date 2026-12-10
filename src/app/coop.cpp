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
constexpr uint8_t kShapeList = 0xA0;   // per-block object id
constexpr uint8_t kPlayerX = 0xB3;
constexpr uint8_t kFuelHi = 0xB7, kFuelLo = 0xB8;
constexpr uint8_t kLivesPtr = 0xC0;
constexpr uint8_t kGameMode = 0xC6;    // 0 running, $FF game over, else intro scroll
constexpr uint8_t kScorePtr = 0xCD;    // 6 digit pointers (lo, hi)
constexpr uint8_t kSoundId = 0xF8, kSoundCnt = 0xF9, kExplodeSound = 0xFA;
constexpr uint16_t kHitCheckPc = 0x06B3;  // where the ROM reads kHitIdx after the kernel

constexpr int kIdPlane = 4, kIdBridge = 8, kIdFuel = 10;
constexpr int kBlocks = 6;
constexpr int kHudTop = 201;           // first frame row of the status bar
constexpr int kJetWidth = 8;
constexpr int kMissileSpeed = 6;       // rows per frame, same as the ROM's missile
constexpr int kMissileLen = 6;

// RGBA (R in the low byte), our own colours for player 2.
constexpr uint32_t kP2Color = 0xFF14FF39u;     // fluorescent green (57, 255, 20)
constexpr uint32_t kFireA = 0xFF28A0FFu;       // orange
constexpr uint32_t kFireB = 0xFF5AF0FFu;       // yellow

uint32_t romScore(const Atari2600& m) {
    uint32_t s = 0;
    for (int i = 0; i < 6; ++i) {
        const uint8_t lo = m.ram(uint8_t(kScorePtr + 2 * i));
        s = s * 10 + (lo < 0x50 ? lo / 8 : (lo == 0x50 ? 9 : 0));  // digits are 8 bytes apart
    }
    return s;
}

// Fallback silhouette until the ROM's jet has been seen (our own drawing).
constexpr uint8_t kFallbackJet[] = {0x10, 0x10, 0x38, 0x38, 0x7C, 0xFE, 0xFE, 0x92, 0x10, 0x38, 0x7C, 0x54};
} // namespace

void Coop::attach(Atari2600& vcs) {
    vcs.setLineTagAddress(kBlockTag);
    vcs.addHook(kHitCheckPc, [this](Atari2600& m) {
        if (!active()) return;
        if (state.pendingHit >= 0 && (m.ram(kHitIdx) & 0x80)) {
            m.setRam(kHitIdx, uint8_t(state.pendingHit));
            state.injected = true;
        }
        state.pendingHit = -1;  // a stale hit could point at another object later
    });
}

void Coop::reset() {
    state = CoopState{};
    state.p2.lives = 3;
}

void Coop::afterStateLoad() {
    state.pendingHit = -1;
    state.injected = false;
    state.p2.missile = false;
    state.p2.invulnerable = 120;
    state.running = false;  // re-synchronised (and repositioned) on the next frame
}

int Coop::p1Lives(const Atari2600& vcs) const {
    const uint8_t lo = vcs.ram(kLivesPtr);
    return lo < 0x50 ? lo / 8 : 0;
}

void Coop::preFrame(PlayerPort& romPort, const PlayerPort& p2) {
    up_ = p2.up; down_ = p2.down; left_ = p2.left; right_ = p2.right; fire_ = p2.fire;
    romLeftRight_ = romPort.left || romPort.right;
    if (!state.running) {
        // Before take-off the ROM waits for any joystick input: either player starts it.
        romPort.up |= p2.up; romPort.down |= p2.down; romPort.fire |= p2.fire;
        return;
    }
    if (!state.p2.alive) return;
    // Shared scroll speed: anyone can accelerate; slow down only if nobody accelerates.
    const bool up = romPort.up || p2.up;
    const bool down = (romPort.down || p2.down) && !up;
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
    const int p1Left = (centre2 - gap) / 2 - w;
    const int p2Left = (centre2 + gap + 1) / 2;
    if (p1Left < l || p2Left + w - 1 > r) return;     // too narrow: keep the defaults
    vcs.setRam(kPlayerX, uint8_t(p1Left - 1));        // the ROM draws its jet 1 px right of X
    p2Slot_ = p2Left;
    CoopJet& j = state.p2;
    j.x = float(p2Left);
    j.vx = 0;
    j.missile = false;
    j.explodeTimer = 0;
    j.respawnTimer = 0;
    j.alive = j.lives > 0;
    j.invulnerable = 0;
}

void Coop::respawnNear(const Atari2600& vcs, int protectFrames) {
    CoopJet& j = state.p2;
    // Spawn beside player 1 (right side first, then left), never on the bank.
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
                if (t.frameLayers[row * Tia::kWidth + px] & (L_PF | L_P1)) return false;
            }
        }
        return true;
    };
    // Player 2's fixed slot (from the take-off position) when it is clear;
    // otherwise the nearest clear spot beside player 1 (islands, narrow river).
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
    j.alive = j.lives > 0;
    j.invulnerable = protectFrames;
}

void Coop::addLife() { state.p2.lives = std::min(state.p2.lives + 1, 9); }

void Coop::crash(Atari2600& vcs) {
    CoopJet& j = state.p2;
    j.alive = false;
    j.missile = false;
    j.explodeTimer = 48;
    j.respawnTimer = 150;
    j.lives = std::max(0, j.lives - 1);
    if (vcs.ram(kExplodeSound) < 23) vcs.setRam(kExplodeSound, 23);  // ROM's explosion noise
}

void Coop::postFrame(Atari2600& vcs) {
    if (!active()) return;
    ++state.frame;
    const Tia& t = vcs.tia;
    CoopJet& j = state.p2;

    // --- game flow -------------------------------------------------------
    const uint8_t mode = vcs.ram(kGameMode);
    if (mode == 0xFF) state.gameOver = true;
    else if (state.gameOver) reset();  // a new game started

    // --- scoring: points earned this frame go to whoever caused them ------
    const uint32_t team = romScore(vcs);
    if (team > state.teamScore) {
        const uint32_t diff = team - state.teamScore;
        if (state.injected) {
            const uint32_t before = j.score;
            j.score += diff;
            if (rules_ == CoopRules::OwnIt && j.score / 10000 > before / 10000) addLife();
        } else {
            state.p1Score += diff;
        }
        if (rules_ == CoopRules::Joint && team / 10000 > state.teamScore / 10000) addLife();
    } else if (team < state.teamScore) {
        state.p1Score = team;  // score went back (new game / load): resync
        j.score = 0;
    }
    state.teamScore = team;
    state.injected = false;

    const bool running = mode == 0;
    captureSprite(vcs);
    // New life / section restart. If the jets were parked side by side, they
    // simply take off from there.
    if (running && !state.running && !state.parked) respawnNear(vcs, 90);
    state.running = running;
    if (!running) {
        j.missile = false;
        // While the ROM shows the jet waiting for take-off, park player 2 beside it.
        int p0 = 0;
        for (int y = jetTop_; y < std::min(jetTop_ + 14, t.frameLines); ++y)
            for (int x = 0; x < Tia::kWidth; ++x) p0 += (t.frameLayers[y * Tia::kWidth + x] & L_P0) ? 1 : 0;
        state.parked = p0 >= 10 && j.lives > 0;
        if (state.parked) {
            respawnNear(vcs, 0);   // fallback position (also when the river is narrow)
            parkSymmetric(vcs);
        }
        return;
    }
    state.parked = false;

    // --- dead: explosion, then respawn next to player 1 -------------------
    if (!j.alive) {
        if (j.explodeTimer > 0) --j.explodeTimer;
        if (j.respawnTimer > 0 && --j.respawnTimer == 0 && j.lives > 0) respawnNear(vcs, 120);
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
                    if (id >= kIdPlane && id != 9) state.pendingHit = b;  // houses are scenery
                }
                j.missile = false;
            } else if (l & L_PF) {
                j.missile = false;  // hit the river bank
            }
        }
    }

    // --- jet collisions --------------------------------------------------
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
                    crash(vcs);
                    return;
                }
            } else if ((l & L_PF) && j.invulnerable == 0) {
                crash(vcs);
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

void Coop::draw(std::vector<uint32_t>& rgba, int w, int h, int ext, int y0) const {
    if (!active() || !(state.running || state.parked)) return;
    const CoopJet& j = state.p2;
    auto put = [&](int fx, int row, uint32_t c) {
        const int px = ext + fx, py = row - y0;
        if (px >= 0 && px < w && py >= 0 && py < h) rgba[size_t(py) * w + px] = c;
    };
    const uint8_t* shape = spriteH_ ? sprite_.data() : kFallbackJet;
    const int sh = spriteH_ ? spriteH_ : int(sizeof(kFallbackJet));
    const int ix = int(std::lround(j.x));

    if (j.alive) {
        const bool blink = j.invulnerable > 0 && ((j.invulnerable / 4) & 1);
        if (!blink)
            for (int r = 0; r < sh; ++r)
                for (int c = 0; c < kJetWidth; ++c)
                    if (shape[r] & (0x80 >> c)) put(ix + c, jetTop_ + r, kP2Color);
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
        for (int k = 0; k < kMissileLen; ++k) put(int(j.missileX), int(j.missileY) + k, kP2Color);
}

} // namespace rr

// SPDX-License-Identifier: MIT
#include "game_session.h"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace rr {

namespace {
constexpr char kStateMagic[8] = {'R', 'R', 'P', 'C', 'S', 'T', '0', '1'};
constexpr uint8_t kGameVariation = 0x80;  // 0 = one player, 1 = two players
constexpr double kCpuHz = 3579545.0 / 3.0;
} // namespace

bool GameSession::start(const RomInfo& rom, int players, CoopRules coop, bool autoStart) {
    if (rom.data4k.size() != 4096) return false;
    rom_ = rom;
    players_ = std::clamp(players, 1, 2);
    vcs_ = std::make_unique<Atari2600>();
    vcs_->loadRom(rom.data4k);
    vcs_->powerOn();
    coop_.setRules(CoopRules::Off);
    coop_.attach(*vcs_);
    cropTop_ = -1;
    pendingStart_ = 0;
    lastCycles_ = 0;
    // Let the ROM boot, then select the mode and press RESET.
    for (int i = 0; i < 10; ++i) vcs_->runFrame();
    if (autoStart) begin(players, coop);
    vcs_->tia.audioOut.clear();
    return true;
}

void GameSession::begin(int players, CoopRules coop) {
    // Co-op runs on the ROM's one-player game; player 2 is our own layer.
    players_ = coop != CoopRules::Off ? 1 : std::clamp(players, 1, 2);
    coop_.setRules(coop);
    coop_.setSoloBar(coop == CoopRules::Off && players_ == 1);
    coop_.reset();
    if (!vcs_) return;
    vcs_->setRam(kGameVariation, uint8_t(players_ - 1));
    pendingStart_ = 4;
}

void GameSession::runFrame(const ConsoleInput& in, int runAhead) {
    if (!vcs_) return;
    uint8_t swcha = 0xFF;
    auto port = [&](const PlayerPort& p, int shift) {
        if (p.right) swcha &= uint8_t(~(0x80 >> shift));
        if (p.left) swcha &= uint8_t(~(0x40 >> shift));
        if (p.down) swcha &= uint8_t(~(0x20 >> shift));
        if (p.up) swcha &= uint8_t(~(0x10 >> shift));
    };
    PlayerPort romP1 = in.port[0];
    if (coop_.active()) coop_.preFrame(romP1, in.port[0], in.port[1]);
    port(romP1, 0);
    if (!coop_.active()) port(in.port[1], 4);

    uint8_t swchb = 0x34;  // unused bits read as 1 on most consoles
    bool reset = in.reset;
    if (pendingStart_ > 0) {
        vcs_->setRam(kGameVariation, uint8_t(players_ - 1));
        reset = true;
        --pendingStart_;
    }
    if (!reset) swchb |= 0x01;
    if (!in.select) swchb |= 0x02;
    if (in.colorTv) swchb |= 0x08;
    if (in.difficultyA[0]) swchb |= 0x40;
    if (in.difficultyA[1]) swchb |= 0x80;

    vcs_->riot.swcha = swcha;
    vcs_->riot.swchb = swchb;
    vcs_->tia.fire[0] = romP1.fire;
    vcs_->tia.fire[1] = coop_.active() ? false : in.port[1].fire;
    vcs_->runFrame();
    coop_.postFrame(*vcs_);

    const uint64_t c = vcs_->cycles - lastCycles_;
    lastCycles_ = vcs_->cycles;
    if (c > 10000 && c < 40000) frameRate_ = frameRate_ * 0.9 + (kCpuHz / double(c)) * 0.1;

    if (runAhead > 0) {
        // Keep this frame's audio, look ahead with the same input, show that
        // frame, then roll back to the real timeline.
        std::vector<uint8_t> audio = std::move(vcs_->tia.audioOut);
        const std::vector<uint8_t> state = vcs_->saveState();
        const CoopState coopState = coop_.state;  // the ROM hook may touch it
        for (int i = 0; i < runAhead; ++i) vcs_->runFrame();
        convertFrame();
        vcs_->loadState(state);
        coop_.state = coopState;
        vcs_->tia.audioOut = std::move(audio);
    } else {
        convertFrame();
    }
}

void GameSession::selectPlayers(int players) { begin(players, CoopRules::Off); }

void GameSession::convertFrame() {
    const Tia& t = vcs_->tia;
    const int lines = std::min(t.frameLines, Tia::kMaxLines);
    // Crop exactly to the visible (non-VBLANK) lines. Lock the crop once found so
    // the picture never jumps; re-detect only after a large change.
    int top = -1, bottom = -1;
    for (int y = 0; y < lines; ++y)
        for (int x = 0; x < Tia::kWidth; ++x)
            if (!(t.frameLayers[y * Tia::kWidth + x] & L_BLANK)) {
                if (top < 0) top = y;
                bottom = y;
                break;
            }
    if (top >= 0 && (cropTop_ < 0 || std::abs(top - cropTop_) > 12 || std::abs(bottom - cropBottom_) > 12)) {
        cropTop_ = top;
        cropBottom_ = bottom;
    }
    const int y0 = cropTop_ < 0 ? 40 : cropTop_;
    const int h = cropTop_ < 0 ? 200 : std::max(16, cropBottom_ - cropTop_ + 1);
    const int ext = extend_;
    const int w = Tia::kWidth + 2 * ext;
    if (w != outW_ || h != outH_) {
        outW_ = w;
        outH_ = h;
        rgba_.assign(size_t(w) * h, 0xFF000000u);
    }

    constexpr uint8_t kObjects = L_P0 | L_P1 | L_M0 | L_M1 | L_BL;
    for (int y = 0; y < h; ++y) {
        const int sy = y0 + y;
        uint32_t* row = &rgba_[size_t(y) * w];
        if (sy >= lines) {
            std::fill(row, row + w, 0xFF000000u);
            continue;
        }
        uint32_t* dst = row + ext;
        const uint8_t* col = &t.frameColor[sy * Tia::kWidth];
        const uint8_t* lay = &t.frameLayers[sy * Tia::kWidth];
        for (int x = 0; x < Tia::kWidth; ++x) dst[x] = (lay[x] & L_BLANK) ? 0xFF000000u : palette_[col[x] >> 1];
        // HMOVE "comb": the 8 leftmost pixels are blanked on lines that strobe
        // HMOVE. Optionally fill them with the neighbouring color.
        const bool comb = (lay[0] & L_BLANK) && !(lay[8] & L_BLANK);
        if (hideHmove_ && comb) std::fill(dst, dst + 8, dst[8]);

        if (ext > 0) {
            // Widescreen fill: continue the scenery colour found at each edge
            // (skipping sprites so enemies are never smeared outwards).
            auto edge = [&](int from, int step) -> uint32_t {
                for (int i = 0, x = from; i < 24; ++i, x += step)
                    if (!(lay[x] & (kObjects | L_BLANK))) return dst[x];
                return (lay[from] & L_BLANK) ? 0xFF000000u : dst[from];
            };
            const uint32_t left = edge(comb ? 8 : 0, 1);
            const uint32_t right = edge(Tia::kWidth - 1, -1);
            std::fill(row, row + ext, left);
            std::fill(row + ext + Tia::kWidth, row + w, right);
        }
    }
    coop_.draw(rgba_, w, h, ext, y0, *vcs_, palette_);
}

StateResult GameSession::saveState(const std::filesystem::path& file) const {
    if (!vcs_) return StateResult::IoError;
    const std::vector<uint8_t> blob = vcs_->saveState();
    std::ofstream f(file, std::ios::binary | std::ios::trunc);
    if (!f) return StateResult::IoError;
    f.write(kStateMagic, sizeof(kStateMagic));
    f.write(rom_.md5.data(), 32);
    const uint32_t n = uint32_t(blob.size());
    f.write(reinterpret_cast<const char*>(&n), 4);
    f.write(reinterpret_cast<const char*>(blob.data()), n);
    return f ? StateResult::Ok : StateResult::IoError;
}

StateResult GameSession::loadState(const std::filesystem::path& file) {
    if (!vcs_) return StateResult::IoError;
    std::ifstream f(file, std::ios::binary);
    if (!f) return StateResult::Empty;
    char magic[8];
    char md5[32];
    uint32_t n = 0;
    f.read(magic, 8);
    f.read(md5, 32);
    f.read(reinterpret_cast<char*>(&n), 4);
    if (!f || std::memcmp(magic, kStateMagic, 8) != 0 || rom_.md5.compare(0, 32, md5, 32) != 0 || n > (1u << 20))
        return StateResult::Incompatible;
    std::vector<uint8_t> blob(n);
    f.read(reinterpret_cast<char*>(blob.data()), n);
    if (!f) return StateResult::Incompatible;
    // Validate on a scratch machine first so a bad file never corrupts the game.
    Atari2600 probe;
    probe.loadRom(rom_.data4k);
    if (!probe.loadState(blob)) return StateResult::Incompatible;
    vcs_->loadState(blob);
    pendingStart_ = 0;
    coop_.afterStateLoad();
    convertFrame();
    return StateResult::Ok;
}

} // namespace rr

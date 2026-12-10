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

bool GameSession::start(const RomInfo& rom, int players) {
    if (rom.data4k.size() != 4096) return false;
    rom_ = rom;
    players_ = std::clamp(players, 1, 2);
    vcs_ = std::make_unique<Atari2600>();
    vcs_->loadRom(rom.data4k);
    vcs_->powerOn();
    cropTop_ = -1;
    pendingStart_ = 0;
    lastCycles_ = 0;
    // Let the ROM boot, then select the number of players and press RESET.
    for (int i = 0; i < 10; ++i) vcs_->runFrame();
    vcs_->setRam(kGameVariation, uint8_t(players_ - 1));
    pendingStart_ = 4;
    vcs_->tia.audioOut.clear();
    return true;
}

void GameSession::runFrame(const ConsoleInput& in) {
    if (!vcs_) return;
    uint8_t swcha = 0xFF;
    auto port = [&](const PlayerPort& p, int shift) {
        if (p.right) swcha &= uint8_t(~(0x80 >> shift));
        if (p.left) swcha &= uint8_t(~(0x40 >> shift));
        if (p.down) swcha &= uint8_t(~(0x20 >> shift));
        if (p.up) swcha &= uint8_t(~(0x10 >> shift));
    };
    port(in.port[0], 0);
    port(in.port[1], 4);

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
    vcs_->tia.fire[0] = in.port[0].fire;
    vcs_->tia.fire[1] = in.port[1].fire;
    vcs_->runFrame();

    const uint64_t c = vcs_->cycles - lastCycles_;
    lastCycles_ = vcs_->cycles;
    if (c > 10000 && c < 40000) frameRate_ = frameRate_ * 0.9 + (kCpuHz / double(c)) * 0.1;
    convertFrame();
}

void GameSession::convertFrame() {
    const Tia& t = vcs_->tia;
    const int lines = t.frameLines;
    // Find the first line that is not VBLANK; lock the crop once found so the
    // picture never jumps (re-detected after a long glitch).
    int top = -1;
    for (int y = 0; y < lines && top < 0; ++y)
        for (int x = 0; x < Tia::kWidth; ++x)
            if (!(t.frameLayers[y * Tia::kWidth + x] & L_BLANK)) { top = y; break; }
    if (top >= 0 && (cropTop_ < 0 || std::abs(top - cropTop_) > 12)) cropTop_ = top;
    const int y0 = std::max(0, cropTop_ < 0 ? 40 : cropTop_ - 2);

    for (int y = 0; y < kOutH; ++y) {
        const int sy = y0 + y;
        uint32_t* dst = &rgba_[size_t(y) * kOutW];
        if (sy >= lines || sy >= Tia::kMaxLines) {
            std::fill(dst, dst + kOutW, 0xFF000000u);
            continue;
        }
        const uint8_t* col = &t.frameColor[sy * Tia::kWidth];
        const uint8_t* lay = &t.frameLayers[sy * Tia::kWidth];
        for (int x = 0; x < kOutW; ++x) dst[x] = (lay[x] & L_BLANK) ? 0xFF000000u : palette_[col[x] >> 1];
        // HMOVE "comb": the 8 leftmost pixels are blanked on lines that strobe
        // HMOVE. Optionally fill them with the neighbouring color.
        if (hideHmove_ && (lay[0] & L_BLANK) && !(lay[8] & L_BLANK))
            std::fill(dst, dst + 8, dst[8]);
    }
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
    convertFrame();
    return StateResult::Ok;
}

} // namespace rr

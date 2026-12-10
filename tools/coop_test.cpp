// Headless co-op test: runs a co-op game with scripted input and prints every
// change of pilot / lives / ROM state, plus PNG snapshots on request.
//   rr_cooptest <rom> [--frames N] [--script P:F0-F1:KEYS ...] [--png-at F out.png]
// KEYS: U D L R F (player P = 1 or 2), e.g. --script 1:300-400:R
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game_session.h"
#include "util/png_write.h"

using namespace rr;

struct Step { int player, from, to; std::string keys; };

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: rr_cooptest <rom> [--frames N] [--script P:F0-F1:KEYS] [--png-at F file]\n");
        return 2;
    }
    int frames = 1200;
    std::vector<Step> script;
    std::vector<std::pair<int, std::string>> pngs;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (a == "--script" && i + 1 < argc) {
            Step s{};
            char keys[16] = {};
            if (std::sscanf(argv[++i], "%d:%d-%d:%15s", &s.player, &s.from, &s.to, keys) == 4) {
                s.keys = keys;
                script.push_back(s);
            }
        } else if (a == "--png-at" && i + 2 < argc) {
            pngs.emplace_back(std::atoi(argv[i + 1]), argv[i + 2]);
            i += 2;
        }
    }
    const RomInfo rom = loadRom(argv[1]);
    if (rom.data4k.empty()) { std::fprintf(stderr, "bad rom\n"); return 1; }

    GameSession game;
    game.start(rom, 2, CoopRules::Joint, true);
    std::string last;
    for (int f = 0; f < frames; ++f) {
        ConsoleInput in;
        for (const Step& s : script) {
            if (f < s.from || f > s.to || s.player < 1 || s.player > 2) continue;
            PlayerPort& p = in.port[s.player - 1];
            for (char k : s.keys) {
                if (k == 'A') {  // autopilot: steer to the middle of the open water ahead, fire
                    const Tia& t = game.machine().tia;
                    const CoopState& c = game.coop().state;
                    const bool rom = c.romPilot == s.player - 1;
                    const int jx = (rom ? int(game.machine().ram(0xB3)) + 1 : int(c.jet.x)) + 3;
                    const int row = 165;
                    auto water = [&](int x) {
                        return x >= 8 && x < Tia::kWidth && !(t.frameLayers[row * Tia::kWidth + x] & L_PF);
                    };
                    if (water(jx)) {
                        int l = jx, r = jx;
                        while (water(l - 1)) --l;
                        while (water(r + 1)) ++r;
                        const int mid = (l + r) / 2 + (rom ? -6 : 6);
                        if (jx < mid - 2) p.right = true;
                        if (jx > mid + 2) p.left = true;
                    }
                    p.fire = (f / 4) & 1;
                }
                if (k == 'U') p.up = true;
                if (k == 'D') p.down = true;
                if (k == 'L') p.left = true;
                if (k == 'R') p.right = true;
                if (k == 'F') p.fire = true;
            }
        }
        game.runFrame(in, 0);
        const CoopState& c = game.coop().state;
        char line[256];
        std::snprintf(line, sizeof(line),
                      "pilot=P%d mode=%02X running=%d jetAlive=%d lives=%d/%d out=%d/%d score=%u/%u team=%u romX=%d jetX=%.0f",
                      c.romPilot + 1, game.machine().ram(0xC6), int(c.running), int(c.jet.alive), c.lives[0],
                      c.lives[1], int(c.out[0]), int(c.out[1]), c.score[0], c.score[1], c.teamScore,
                      game.machine().ram(0xB3), c.jet.x);
        // Print only when something other than positions changed.
        std::string key = line;
        key = key.substr(0, key.find(" romX="));
        if (key != last) {
            std::printf("%5d  %s\n", f, line);
            last = key;
        }
        for (const auto& [pf, file] : pngs)
            if (pf == f) writePngRgba(file, game.outW(), game.outH(), game.frame().data());
    }
    return 0;
}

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
    CoopRules rules = CoopRules::Joint;
    int traceFrom = -1, traceTo = -1;
    bool pinX = false;
    struct Poke { int frame; unsigned addr, value; };
    std::vector<Poke> pokes;  // --trace F0-F1: ROM jet X, X speed and drawn shape per frame
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--rivals") rules = CoopRules::OwnIt;
        else if (a == "--pin-x") pinX = true;
        else if (a == "--poke" && i + 1 < argc) {  // --poke F:ADDR:VAL (hex address and value)
            Poke p{};
            if (std::sscanf(argv[++i], "%d:%x:%x", &p.frame, &p.addr, &p.value) == 3) pokes.push_back(p);
        }
        else if (a == "--trace" && i + 1 < argc) std::sscanf(argv[++i], "%d-%d", &traceFrom, &traceTo);
        else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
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
    game.start(rom, 2, rules, true);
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
        for (const Poke& p : pokes)
            if (p.frame == f) game.machine().setRam(uint8_t(p.addr), uint8_t(p.value));
        game.runFrame(in, 0);
        const CoopState& c = game.coop().state;
        if (f >= traceFrom && f <= traceTo) {
            const Tia& t = game.machine().tia;
            std::string rows;
            int minX = 160;
            for (int y = 140; y < 201 && y < t.frameLines; ++y)
                for (int x = 0; x < Tia::kWidth; ++x)
                    if (t.frameLayers[y * Tia::kWidth + x] & L_P0) minX = std::min(minX, x);
            for (int y = 140; y < 201 && y < t.frameLines; ++y) {
                unsigned bits = 0;
                for (int k = 0; k < 8 && minX + k < Tia::kWidth; ++k)
                    if (t.frameLayers[y * Tia::kWidth + minX + k] & L_P0) bits |= 0x80u >> k;
                if (bits) { char b[4]; std::snprintf(b, sizeof(b), "%02X", bits); rows += b; }
            }
            std::printf("T %5d in=%s%s B3=%3d B4=%02X B5=%02X fuel=%02X%02X mode=%02X left=%3d shape=%s | p2in=%s%s "
                        "jetX=%.4f bank=%d ovFuel=%04X\n",
                        f, in.port[0].left ? "L" : "-", in.port[0].right ? "R" : "-", game.machine().ram(0xB3),
                        game.machine().ram(0xB4), game.machine().ram(0xB5), game.machine().ram(0xB7),
                        game.machine().ram(0xB8), game.machine().ram(0xC6), minX, rows.c_str(),
                        in.port[1].left ? "L" : "-", in.port[1].right ? "R" : "-", c.jet.x, c.jet.bank, c.ovFuel);
            if (pinX) game.machine().setRam(0xB3, 76);  // keep the jet mid-river to measure top speed
        }
        char line[320];
        std::snprintf(line, sizeof(line),
                      "pilot=P%d mode=%02X running=%d jetAlive=%d lives=%d/%d out=%d/%d score=%u/%u team=%u winner=%d "
                      "romX=%d jetX=%.0f dist=%u/%u",
                      c.romPilot + 1, game.machine().ram(0xC6), int(c.running), int(c.jet.alive), c.lives[0],
                      c.lives[1], int(c.out[0]), int(c.out[1]), c.score[0], c.score[1], c.teamScore, c.winner,
                      game.machine().ram(0xB3), c.jet.x, c.dist[0] / 16, c.dist[1] / 16);
        // Print only when something other than positions / distance changed.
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

// rr_headless: runs the core without a window for automated testing.
//   rr_headless <rom> [--frames N] [--png out.png] [--scale S] [--press F:KEYS:LEN ...]
// KEYS: R=reset S=select F=fire L=left Rt=right U=up D=down (P1), e.g. --press 60:R:5
// SPDX-License-Identifier: MIT
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/atari2600.h"
#include "core/palette.h"
#include "core/rom.h"
#include "util/png_write.h"

using namespace rr;

struct Press { int frame; std::string keys; int len; };

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: rr_headless <rom> [--frames N] [--png out.png] [--press F:KEYS:LEN]\n");
        return 2;
    }
    int frames = 120, scale = 1;
    std::string png;
    std::vector<Press> presses;
    std::vector<int> dumpAt;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (a == "--png" && i + 1 < argc) png = argv[++i];
        else if (a == "--scale" && i + 1 < argc) scale = std::atoi(argv[++i]);
        else if (a == "--dump-at" && i + 1 < argc) dumpAt.push_back(std::atoi(argv[++i]));
        else if (a == "--press" && i + 1 < argc) {
            Press p{};
            char keys[32] = {};
            if (std::sscanf(argv[++i], "%d:%31[^:]:%d", &p.frame, keys, &p.len) == 3) {
                p.keys = keys;
                presses.push_back(p);
            }
        }
    }

    RomInfo rom = loadRom(argv[1]);
    std::printf("ROM: status=%d md5=%s variant=%s\n", int(rom.status), rom.md5.c_str(), rom.variant.c_str());
    if (rom.data4k.empty()) return 1;

    Atari2600 vcs;
    vcs.loadRom(rom.data4k);
    vcs.powerOn();
    vcs.setLineTagAddress(0xDE);  // River Raid kernel block counter (for --layers)
    const auto pal = makeNtscPalette();

    auto dump = [&](const std::string& path) {
        const int lines = vcs.tia.frameLines;
        std::vector<uint32_t> img(size_t(160 * scale * 2) * lines * scale);
        const int W = 160 * scale * 2;
        for (int y = 0; y < lines * scale; ++y)
            for (int x = 0; x < W; ++x)
                img[size_t(y) * W + x] = pal[vcs.tia.frameColor[(y / scale) * 160 + x / (scale * 2)] >> 1];
        writePngRgba(path, W, lines * scale, img.data());
        std::printf("wrote %s (%dx%d, %d lines)\n", path.c_str(), W, lines * scale, lines);
    };

    const auto t0 = std::chrono::steady_clock::now();
    for (int f = 0; f < frames; ++f) {
        uint8_t swcha = 0xFF, swchb = 0x0B;
        bool fire = false;
        for (const auto& p : presses) {
            if (f < p.frame || f >= p.frame + p.len) continue;
            if (p.keys.find('R') != std::string::npos && p.keys.find("Rt") == std::string::npos) swchb &= ~0x01;
            if (p.keys.find('S') != std::string::npos) swchb &= ~0x02;
            if (p.keys.find('F') != std::string::npos) fire = true;
            if (p.keys.find('L') != std::string::npos) swcha &= ~0x40;
            if (p.keys.find("Rt") != std::string::npos) swcha &= ~0x80;
            if (p.keys.find('U') != std::string::npos) swcha &= ~0x10;
            if (p.keys.find('D') != std::string::npos) swcha &= ~0x20;
        }
        vcs.riot.swcha = swcha;
        vcs.riot.swchb = swchb;
        vcs.tia.fire[0] = fire;
        if (!vcs.runFrame()) {
            std::printf("CPU jammed at frame %d pc=%04X\n", f, vcs.cpu.pc);
            break;
        }
        vcs.tia.audioOut.clear();
        for (int d : dumpAt)
            if (d == f && !png.empty()) dump(png.substr(0, png.size() - 4) + "_" + std::to_string(f) + ".png");
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("ran %d frames in %.1f ms (%.0f fps), cycles=%llu, lines/frame=%d\n", frames, ms,
                frames * 1000.0 / ms, (unsigned long long)vcs.cycles, vcs.tia.frameLines);
    std::printf("RAM:");
    for (int i = 0; i < 128; ++i) std::printf("%s%02X", (i % 16) ? " " : "\n  ", vcs.riot.ram[i]);
    std::printf("\n");
    if (!png.empty()) dump(png);
    for (int i = 2; i < argc; ++i) {
        if (std::string(argv[i]) != "--layers" || i + 2 >= argc) continue;
        const int from = std::atoi(argv[i + 1]), to = std::atoi(argv[i + 2]);
        for (int ln = from; ln <= to && ln < vcs.tia.frameLines; ++ln) {
            std::printf("%3d %02X ", ln, vcs.tia.frameLineTag[ln]);
            for (int xx = 0; xx < 160; ++xx) {
                const uint8_t l = vcs.tia.frameLayers[ln * 160 + xx];
                char c = '.';
                if (l & L_BLANK) c = ' ';
                else if ((l & L_P0) && (l & L_P1)) c = 'X';
                else if (l & L_P0) c = '0';
                else if (l & L_P1) c = '1';
                else if (l & L_M0) c = 'm';
                else if (l & L_BL) c = 'b';
                else if (l & L_PF) c = '#';
                std::putchar(c);
            }
            std::putchar('\n');
        }
    }
    return 0;
}

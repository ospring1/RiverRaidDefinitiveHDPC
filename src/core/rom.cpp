// SPDX-License-Identifier: MIT
#include "rom.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace rr {

// ---------------------------------------------------------------------------
// MD5 (RFC 1321)
// ---------------------------------------------------------------------------
namespace {
constexpr uint32_t kS[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                             5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                             4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                             6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
uint32_t kK[64];
bool kInit = [] {
    for (int i = 0; i < 64; ++i) {
        const double v = std::abs(std::sin(double(i + 1)));
        kK[i] = uint32_t(v * 4294967296.0);
    }
    return true;
}();
inline uint32_t rotl(uint32_t x, uint32_t c) { return (x << c) | (x >> (32 - c)); }
} // namespace

std::string md5Hex(const uint8_t* data, size_t len) {
    (void)kInit;
    uint32_t h0 = 0x67452301, h1 = 0xefcdab89, h2 = 0x98badcfe, h3 = 0x10325476;
    std::vector<uint8_t> msg(data, data + len);
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    const uint64_t bits = uint64_t(len) * 8;
    for (int i = 0; i < 8; ++i) msg.push_back(uint8_t(bits >> (8 * i)));

    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t m[16];
        for (int i = 0; i < 16; ++i)
            m[i] = uint32_t(msg[off + i * 4]) | (uint32_t(msg[off + i * 4 + 1]) << 8) |
                   (uint32_t(msg[off + i * 4 + 2]) << 16) | (uint32_t(msg[off + i * 4 + 3]) << 24);
        uint32_t a = h0, b = h1, c = h2, d = h3;
        for (uint32_t i = 0; i < 64; ++i) {
            uint32_t f, g;
            if (i < 16) { f = (b & c) | (~b & d); g = i; }
            else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) % 16; }
            else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) % 16; }
            else { f = c ^ (b | ~d); g = (7 * i) % 16; }
            const uint32_t tmp = d;
            d = c;
            c = b;
            b = b + rotl(a + f + kK[i] + m[g], kS[i]);
            a = tmp;
        }
        h0 += a; h1 += b; h2 += c; h3 += d;
    }
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (uint32_t h : {h0, h1, h2, h3})
        for (int i = 0; i < 4; ++i) {
            const uint8_t byte = uint8_t(h >> (8 * i));
            out += hex[byte >> 4];
            out += hex[byte & 15];
        }
    return out;
}

// ---------------------------------------------------------------------------
// ROM loading
// ---------------------------------------------------------------------------
namespace {
struct KnownDump { const char* md5; const char* variant; };
// Only checksums are listed here; no ROM content is distributed.
constexpr KnownDump kKnown[] = {
    {"393948436d1f4cc3192410bb918f9724", "NTSC (Activision, 1982)"},
};
} // namespace

RomInfo loadRom(const std::filesystem::path& path) {
    RomInfo info;
    info.path = path;
    std::ifstream f(path, std::ios::binary);
    if (!f) return info;
    std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

    // Normalize: 2K is mirrored up to 4K; 8K/16K dumps are accepted only if they
    // are plain mirrors of one 4K image (some dumping tools pad that way).
    if (raw.size() == 2048) {
        raw.insert(raw.end(), raw.begin(), raw.end());
    } else if (raw.size() > 4096 && raw.size() % 4096 == 0) {
        for (size_t off = 4096; off < raw.size(); off += 4096)
            if (!std::equal(raw.begin(), raw.begin() + 4096, raw.begin() + off)) {
                info.status = RomStatus::BadSize;
                return info;
            }
        raw.resize(4096);
    }
    if (raw.size() != 4096) {
        info.status = RomStatus::BadSize;
        return info;
    }
    info.data4k = std::move(raw);
    info.md5 = md5Hex(info.data4k.data(), info.data4k.size());
    info.status = RomStatus::UnknownDump;
    for (const auto& k : kKnown)
        if (info.md5 == k.md5) {
            info.status = RomStatus::Ok;
            info.variant = k.variant;
        }
    return info;
}

RomInfo findRom(const std::filesystem::path& folder) {
    RomInfo best;
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) return best;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(folder, ec)) {
        if (!e.is_regular_file()) continue;
        std::string ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (ext == ".a26" || ext == ".bin" || ext == ".rom") files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& p : files) {
        RomInfo r = loadRom(p);
        if (r.supported()) return r;
        if (best.status == RomStatus::NotFound) best = r;
    }
    return best;
}

} // namespace rr

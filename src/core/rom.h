// ROM discovery and validation. No game data ships with this project: the user
// supplies their own cartridge dump in the game/ folder.
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rr {

std::string md5Hex(const uint8_t* data, size_t len);

enum class RomStatus { Ok, NotFound, BadSize, UnknownDump };

struct RomInfo {
    RomStatus status = RomStatus::NotFound;
    std::filesystem::path path;
    std::vector<uint8_t> data4k;  // normalized 4 KiB image
    std::string md5;              // of the normalized 4 KiB image
    std::string variant;          // e.g. "NTSC (Activision, 1982)"
    bool supported() const { return status == RomStatus::Ok; }
};

// Loads and normalizes a single file (accepts 2K/4K and mirrored 8K/16K dumps).
RomInfo loadRom(const std::filesystem::path& path);
// Scans a folder for the first supported dump (*.a26, *.bin, *.rom).
RomInfo findRom(const std::filesystem::path& folder);

} // namespace rr

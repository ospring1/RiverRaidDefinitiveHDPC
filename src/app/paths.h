// Portable folder layout, relative to the executable:
//   game/      the user's own ROM dump (never distributed)
//   mods/      mods (see docs/MODDING.md)
//   texture/   HD texture packs (see docs/TEXTURE_PACKS.md)
//   save/      high scores, save states (save/states) and screenshots
//   logs/      one log per session (riverraid_<date>.log) and crash dumps, for bug reports
//   riverraid.ini  settings
// SPDX-License-Identifier: MIT
#pragma once
#include <filesystem>

namespace rr {

struct Paths {
    std::filesystem::path base, game, mods, texture, save, states, screenshots, config, log;
    static Paths init();  // resolves and creates the folders
};

std::filesystem::path pathFromUtf8(const char* s);
std::string pathToUtf8(const std::filesystem::path& p);

} // namespace rr

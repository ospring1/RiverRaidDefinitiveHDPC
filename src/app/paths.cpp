// SPDX-License-Identifier: MIT
#include "paths.h"

#include <SDL3/SDL.h>

namespace rr {

std::filesystem::path pathFromUtf8(const char* s) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s)));
}

std::string pathToUtf8(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}

Paths Paths::init() {
    Paths p;
    const char* basePath = SDL_GetBasePath();
    p.base = basePath ? pathFromUtf8(basePath) : std::filesystem::current_path();
    p.game = p.base / "game";
    p.mods = p.base / "mods";
    p.texture = p.base / "texture";
    p.save = p.base / "save";
    p.states = p.save / "states";
    p.screenshots = p.save / "screenshots";
    p.config = p.base / "riverraid.ini";
    p.log = p.base / "riverraid.log";
    std::error_code ec;
    for (const auto& d : {p.game, p.mods, p.texture, p.save, p.states, p.screenshots})
        std::filesystem::create_directories(d, ec);
    return p;
}

} // namespace rr

// SPDX-License-Identifier: MIT
#include "gl.h"

#include <SDL3/SDL.h>

namespace rr::gl {

#define RR_GL_DEFINE(type, name) type name = nullptr;
RR_GL_FUNCS(RR_GL_DEFINE)
#undef RR_GL_DEFINE

bool load() {
    bool ok = true;
#define RR_GL_LOAD(type, name)                                                     \
    name = reinterpret_cast<type>(SDL_GL_GetProcAddress("gl" #name));              \
    if (!name) { SDL_Log("OpenGL: missing gl%s", #name); ok = false; }
    RR_GL_FUNCS(RR_GL_LOAD)
#undef RR_GL_LOAD
    return ok;
}

} // namespace rr::gl

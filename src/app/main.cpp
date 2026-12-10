// SPDX-License-Identifier: MIT
#include <SDL3/SDL_main.h>

#include "app.h"

int main(int argc, char** argv) {
    rr::App app;
    return app.run(argc, argv);
}

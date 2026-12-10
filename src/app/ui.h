// Launcher and in-game menus (Dear ImGui).
// SPDX-License-Identifier: MIT
#pragma once

namespace rr {
class App;
namespace ui {

void applyStyle(float scale);
void drawLauncher(App& app);
void drawPauseMenu(App& app);
void drawModeSelect(App& app);  // mode menu over the running game
void drawOverlay(App& app);  // FPS counter, OSD messages, pause banner

} // namespace ui
} // namespace rr

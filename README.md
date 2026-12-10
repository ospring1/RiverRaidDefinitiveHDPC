# River Raid PC Launcher

A modern PC runtime for **River Raid** (Atari 2600, 1982). It runs **your own cartridge dump** on an
accurate, from-scratch Atari 2600 core and adds what a modern port should have: any resolution and
refresh rate, display and post-processing options, remappable keyboard/mouse/gamepad controls, save
states and (in development) simultaneous **co-op**.

> **No game data is included.** You must provide your own River Raid ROM dump. The launcher
> validates it by checksum and refuses nothing silently: unknown dumps run in plain mode.

## Features

| Area | Status |
|---|---|
| Accurate 6507 CPU (cycle-level bus timing) + TIA video/collisions + RIOT | ✅ |
| Windowed / borderless / exclusive fullscreen, any resolution & refresh rate | ✅ |
| VSync (off / on / adaptive), FPS limiter, FPS counter | ✅ |
| Sharp-bilinear / nearest / bilinear scaling, 4:3 / pixel-perfect / stretch, integer scaling | ✅ |
| CRT effects: scanlines, curvature, shadow mask, vignette; brightness/contrast/saturation/gamma | ✅ |
| Remappable controls per player: keyboard, mouse (buttons + steering), gamepads | ✅ |
| Save states (F5 save / F8 load / F6-F7 slot), screenshots (F12), fast-forward (Tab) | ✅ |
| English UI with Portuguese (Brazil) option | ✅ |
| Original 1–2 player alternating mode | ✅ |
| Co-op: 2 Player Joint, 2 Player Own It, 1 Player Escort | 🚧 planned |
| Enhanced HD renderer (MSAA/FXAA, frame interpolation, widescreen, HD texture packs) | 🚧 planned |
| Mods (`mods/`) | 🚧 planned |

See [docs/ROADMAP.md](docs/ROADMAP.md) for the full plan, known bugs and progress log.

## Folder layout (next to the executable)

```
RiverRaidLauncher.exe
game/       <- put your River Raid .a26 dump here
mods/       <- mods
texture/    <- HD texture packs
save/       <- save states, screenshots, high scores
riverraid.ini
```

You can also drag & drop the ROM onto the window, or use **Select ROM...** in the launcher.

## Default controls

| Action | Player 1 | Player 2 | Gamepad |
|---|---|---|---|
| Move | Arrows / WASD | IJKL / Numpad 8456 | D-pad / left stick |
| Fire | Space / Left mouse | Right Shift / Numpad 0 | A (South) / right trigger |
| Start (Game Reset) | Enter / F2 | | Start |
| Game Select | Backspace | | Back |
| Settings menu | F1 / Esc | | Guide |
| 1 player / 2 players | F3 / F4 | | |
| Save / Load state | F5 / F8 (F6/F7 change slot) | | |
| Fullscreen / FPS / Screenshot | F11 / F10 / F12 | | |
| Fast forward (hold) | Tab | | |

Everything is rebindable in **Settings → Controls** (right-click a binding to clear it).

## Building

Requirements: CMake ≥ 3.24, a C++20 compiler, Git (dependencies are fetched automatically:
[SDL3](https://github.com/libsdl-org/SDL) (zlib) and [Dear ImGui](https://github.com/ocornut/imgui) (MIT)).

**Windows (MSVC):**
```powershell
.\build.ps1             # Release -> build\src\app\RiverRaidLauncher.exe
.\build.ps1 -NoApp      # core + headless test tool only
```

**Linux / macOS:**
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Testing tools

* `rr_headless <rom> --frames N --png out.png --press 30:R:5` runs the core without a window and
  dumps frames (used to validate emulation).
* `RiverRaidLauncher --smoke-test 4` starts the game, runs 4 s, saves a screenshot and exits.

## Credits & references

* Thomas Jentzsch's commented River Raid disassembly ([MiniDig](https://www.qotile.net/minidig/))
  was used as a reference for the RAM map and game flow. No part of it is included here.
* Atari 2600 hardware documentation by the AtariAge / Stella communities.

## Português

Launcher moderno para rodar **River Raid (Atari 2600)** no PC usando **o seu próprio dump da ROM**
(coloque na pasta `game/`). Nenhum arquivo do jogo é distribuído. A interface é em inglês por padrão
e pode ser trocada para português em **Settings → Language**. O plano completo, os bugs conhecidos e
o progresso estão em [docs/ROADMAP.md](docs/ROADMAP.md).

## License

MIT, see [LICENSE](LICENSE). River Raid is © 1982 Activision; this project is not affiliated with
or endorsed by Activision.

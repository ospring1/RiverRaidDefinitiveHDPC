<p align="center"><img src="assets/icon.png" alt="River Raid PC" width="200"></p>

# RiverRaidDefinitiveHDPC

**RiverRaidDefinitiveHDPC** by **Spring — Spring Code**

Unofficial native Windows port of River Raid (Atari 2600, 1982): any resolution and refresh rate, display and CRT
options, simultaneous **2-player co-op**, remappable keyboard/mouse/controller per player, save states and a PC
launcher. Version **1.0**.

Built on its own from-scratch Atari 2600 core (6507 CPU, TIA, RIOT), keeping the original game logic intact: the
co-op layer runs on top of the original program without changing it.

**Requires your own copy of the game; no game data included.**

## What it adds

| Area | Improvement |
|---|---|
| Video | Windowed, borderless or exclusive fullscreen at any resolution and refresh rate; VSync off / on / adaptive. |
| Frame rate | FPS limit presets or any custom value (0 = unlimited), optional FPS counter; the game itself keeps its original timing (about 59.5 frames per second). |
| Picture | Original 4:3, pixel-perfect or stretch; integer scaling; sharp-bilinear, nearest or bilinear filtering. The original picture is always available: every enhancement is an option. |
| Color | Original palette or vivid RGB, plus vibrance, brightness, contrast, saturation and gamma. |
| CRT | Scanlines, curvature, shadow mask and vignette. |
| Co-op | **2 Players Co-op: Team** and **Co-op: Rivals**: two jets side by side (player 2 in fluorescent green), own lives and score for each player, shared scroll speed and fuel. The level only restarts when both players are down: if one crashes while the other is flying, the survivor carries on. |
| Game modes | In-game mode menu over the running game (1 player, 2 players alternating as the original, Co-op Team, Co-op Rivals); F3 / F4 select 1 or 2 players. |
| Controls | Keyboard, mouse and controller for each player, every action remappable; each player picks their own controller. |
| Input lag | Run-ahead and a fixed-timestep loop for low latency. |
| Save states | F5 / F8 quick save and load with slots (F6 / F7). |
| Fullscreen | The cursor hides while playing; hold **Alt** or open the menu (**F1**) to get it back. |
| Languages | English (default) and Brazilian Portuguese. |
| Portable | Put your ROM in the `game` folder; settings and saves stay next to the executable. |

## Requirements

- Windows 10/11 64-bit and a GPU with OpenGL 3.3 or newer
- Your own copy of **River Raid (Activision, 1982)** for the Atari 2600, NTSC, as a 4 KB `.a26` / `.bin` dump
- Recommended dump: MD5 `393948436d1f4cc3192410bb918f9724`. Other dumps run in plain mode (no co-op)

## Installing

1. Extract the release.
2. Copy your ROM into the `game` folder next to `RiverRaidLauncher.exe`:
   ```
   RiverRaidDefinitiveHDPC\
   ├── RiverRaidLauncher.exe
   ├── game\                  (your River Raid ROM, any name)
   ├── mods\
   ├── texture\
   ├── save\                  (save states, screenshots)
   └── logs\                  (created on first run: session logs for bug reports)
   ```
3. Run `RiverRaidLauncher.exe` and press **Play**. You can also drag and drop the ROM onto the window.

Mods and texture packs you add are your own responsibility; none are included.

## Controls

| Action | Player 1 | Player 2 | Controller |
|---|---|---|---|
| Move | W A S D | Arrow keys / Numpad 8 5 4 6 | D-pad / left stick |
| Fire | Space / left mouse button | Right Ctrl / Numpad 0 | A / Cross |
| Start (Game Reset) | Enter / F2 | | Start |
| Game Select | Backspace | | Back |
| Pause | P / Pause | | |
| Menu | F1 / Esc | | Guide |
| 1 player / 2 players | F3 / F4 | | |
| Save / load state | F5 / F8 (F6 / F7 change slot) | | |
| Fullscreen / FPS / screenshot | F11 / F10 / F12 | | |
| Fast forward (hold) | Tab | | |

Every binding can be changed in **Settings > Controls** (right-click a binding to clear it). Player 1 uses
controller #1 and player 2 controller #2 by default; both can be changed there.

## Known issues

- Co-op: player 2's jet does not bank when turning, and its missile flies straight (the original one is guided on
  difficulty B).
- Co-op: the fuel gauge is shared; separate gauges per player are planned.
- Save states do not store all of the co-op state (player 2's score and lives are only partly restored).
- The HD renderer (MSAA/FXAA, frame interpolation, widescreen, HD texture packs) and mods are not done yet.

Full list, progress log and plans (in Portuguese): [docs/ROADMAP.md](docs/ROADMAP.md).

## Roadmap

1. Co-op: banking sprite and guided missile for player 2, separate fuel gauges, co-op state in save states.
2. 1 Player Escort mode (wingman).
3. HD renderer: MSAA/FXAA, frame interpolation, widescreen and HD texture packs (`texture` folder).
4. Mods (`mods` folder).
5. Online co-op (rollback): the core is deterministic and serializable.

## Reporting bugs

Open an issue with what you were doing and the game mode, and attach the newest log from the `logs` folder
(`riverraid_YYYY-MM-DD_HH-MM-SS.log`): it lists the version, your GPU, display, ROM checksum and settings, and the
events of the session. If the game closes with an error it also writes a `.dmp` file with the same name: attach
both. The last 10 sessions are kept; **Settings > About > logs/** opens the folder. A save state (`save` folder) and
a screenshot (F12) help too.

## Building from source

Requires CMake 3.24 or newer, a C++20 compiler and Git. Dependencies are downloaded automatically:
[SDL3](https://github.com/libsdl-org/SDL) (zlib) and [Dear ImGui](https://github.com/ocornut/imgui) (MIT).

**Windows (Visual Studio Build Tools):**
```powershell
.\build.ps1             # Release -> build\src\app\RiverRaidLauncher.exe
.\build.ps1 -NoApp      # core and rr_headless only (no SDL3 download)
```

**Linux / macOS:**
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Test tools (need your ROM):

- `rr_headless <rom> --frames N --png out.png` runs the core without a window and saves frames.
- `rr_cooptest <rom> --script P:F0-F1:KEYS` plays a scripted co-op game and logs pilots, lives and scores.
- `RiverRaidLauncher --smoke-test 4 [--mode N] [--bot-p2]` starts the game, runs 4 s, saves a screenshot and exits.

Technical notes: [docs/TECHNICAL.md](docs/TECHNICAL.md).

## Credits

**RiverRaidDefinitiveHDPC** — **Gustavo "Spring" Melo** (Spring Code).

### Projects studied

- River Raid commented disassembly by Thomas Jentzsch ([MiniDig](https://www.qotile.net/minidig/)) — reference for
  the RAM map and game flow; no part of it is included.
- "River Ride PC multi" fan remake — studied for the co-op rules; no code or assets are used.
- Atari 2600 hardware documentation by the AtariAge and Stella communities.

### Tools used

- C++20, CMake, SDL3, Dear ImGui, OpenGL 3.3.

## License

Copyright (c) 2026 Gustavo "Spring" Melo (Spring Code). The code of RiverRaidDefinitiveHDPC is provided under the
MIT License with an attribution notice (see [LICENSE](LICENSE)).

### Attribution

If you use, share, modify or build upon RiverRaidDefinitiveHDPC (code, builds, videos, mods or other derived work),
you must give proper credit to **Gustavo "Spring" Melo (Spring Code)** and link to this repository, and keep the
credits listed above.

## Legal

This project is not affiliated with or endorsed by Activision or Atari. River Raid is a trademark of Activision;
Atari 2600 is a trademark of Atari. This repository and the release builds contain no code or data from the game:
the original program is read from your own ROM dump at run time. You need your own legally obtained copy of the
game.

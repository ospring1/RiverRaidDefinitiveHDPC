<p align="center"><img src="assets/icon.png" alt="River Raid PC" width="200"></p>

# RiverRaidDefinitiveHDPC

**RiverRaidDefinitiveHDPC** by **Spring — Spring Code**

Unofficial native Windows port of River Raid (Atari 2600, 1982): any resolution and refresh rate, widescreen fill
without distortion, display and CRT options, simultaneous **2-player co-op** (Team and Rivals), remappable
keyboard/mouse/controller per player, low input lag, save states and a PC launcher. Version **1.1**.

Built on its own from-scratch Atari 2600 core (6507 CPU, TIA, RIOT), keeping the original game logic intact: the
co-op layer runs on top of the original program without changing it.

**Requires your own copy of the game; no game data included.**

## What's new in 1.1

- **New status bar** in every mode: score, fuel gauge, distance flown and lives as small jets. In Co-op Team the
  score, fuel and distance are shared and each player's lives sit on their own side; in Co-op Rivals everything is
  per player. The original bar is one checkbox away (**Settings > Graphics > Classic status bar**).
- **Co-op rules** as designed: Team shares everything except lives; Rivals has separate scores and fuel tanks, tracks
  each player's distance and announces who got further at game over.
- **Player 2's jet handles exactly like the original**: same sideways acceleration, top speed and banking, measured
  frame by frame. Fixed the wrong (banked) sprite sometimes shown on a jet that was flying straight.
- **Modern picture by default**: widescreen fill, sharp-bilinear filtering and FXAA. The **Original (4:3)** preset
  restores the untouched look.

## What it adds

| Area | Improvement |
|---|---|
| Video | Windowed, borderless or exclusive fullscreen at any resolution and refresh rate; VSync off / on / adaptive. |
| Frame rate | FPS limit presets or any custom value (0 = unlimited), optional FPS counter; the game itself keeps its original timing (about 59.5 frames per second). |
| Widescreen | **Fill the screen** (default): the river banks, road and status bar are extended to any aspect ratio (16:9, 21:9, any window shape) without stretching the game; sprites are never smeared into the extension. Exact vertical crop, no black bars. |
| Picture | Also original 4:3, pixel-perfect or stretch; integer scaling; sharp-bilinear, nearest or bilinear filtering; FXAA; HMOVE bars shown or hidden. The original picture is always available: every enhancement is an option. |
| Status bar | A new status bar in every mode: score, fuel gauge and distance flown in the middle, lives as small jets (in co-op, each player's lives on their own side; in Rivals, everything per player). **Settings > Graphics > Classic status bar** brings back the original one. |
| Presets | One click to **Original (4:3)** (sharp pixels, HMOVE bars, classic status bar, no effects), **Modern (Widescreen)** (fill, sharp-bilinear, FXAA, new status bar) or **Retro CRT**; every option stays adjustable afterwards. |
| Color | NTSC composite or vivid RGB palette, plus vibrance, brightness, contrast, saturation, gamma, palette hue and saturation. |
| CRT | Scanlines, curvature, shadow mask and vignette. |
| Audio | Volume, mute, mute when the window loses focus, optional low-pass filter to soften the raw square waves, adjustable buffer. |
| 2-player modes | Three ways to play with a friend: **Alternating** (the original, one at a time), **Co-op: Team** (two jets at once, everything shared except lives) and **Co-op: Rivals** (two jets at once, separate scores, see who gets furthest). See [2-player modes](#2-player-modes) below. |
| Mode menu | Opens over the running game at start and from **Change Mode** in the pause menu; works with keyboard, mouse or controller. F3 / F4 select 1 or 2 players directly. |
| Controls | Keyboard, mouse (buttons and movement) and controller for each player, three bindings per action, all remappable; each player picks their own controller, with a warning if both pick the same one. Adjustable stick dead zone and mouse sensitivity. |
| Input lag | Run-ahead (0 to 2 frames, removes the ROM's built-in lag), low-latency mode (no driver frame queue) and a fixed-timestep loop. |
| Save states | F5 / F8 quick save and load with slots (F6 / F7), checked against the ROM so a state never loads on the wrong dump. |
| Extras | Screenshots (F12), fast forward (hold Tab), pause on focus loss, option to skip the launcher and start the game directly, drag and drop a ROM onto the window. |
| Fullscreen | The cursor hides while playing and stays inside the window; hold **Alt** or open the menu (**F1**) to get it back. |
| Logs | A log per session in `logs` (version, GPU, display, ROM checksum, settings, events), plus a crash dump if the game closes with an error. Folder paths are not written, so the log does not reveal your user name. |
| Languages | English (default) and Brazilian Portuguese. |
| Portable | Put your ROM in the `game` folder; settings (`riverraid.ini`) and saves stay next to the executable. |

## 2-player modes

Pick the mode in the menu that opens over the game (or later with **Change Mode** in the pause menu):

| Mode | How it plays |
|---|---|
| **1 Player** | The original game. |
| **2 Players (alternating, original)** | The original 2-player game: one jet, players take turns, each with their own score. |
| **2 Players Co-op: Team** | Both jets fly at the same time as one team. **Everything is shared except lives**: score, fuel and speed. Every 10,000 team points gives both players an extra life. The status bar shows the team score, fuel gauge and distance flown in the middle, player 1's lives on the left and player 2's on the right. |
| **2 Players Co-op: Rivals** | Both jets fly at the same time, but against each other: **separate scores and separate fuel tanks**, and each player earns an extra life every 10,000 of their own points. Whoever **gets further while staying alive wins**. The status bar is split in two: player 1's score, fuel gauge and lives on the left, player 2's on the right, and the distance flown by each one in the middle; the winner is announced at game over (same distance: the higher score wins). |

### How simultaneous co-op works

The original game can only draw one jet, so Team and Rivals are built as a separate layer on top of the original
program, which keeps running the river, enemies and scrolling unchanged:

- **Two jets at once.** Player 1 flies the game's own jet; player 2's jet is simulated by the port and drawn on top,
  in fluorescent green, using the jet graphics read from your ROM (level and banked). Both jets handle the same: the
  simulated jet copies the original's sideways acceleration, top speed and banking frame by frame. The jets take off
  side by side, symmetric around the middle of the river.
- **Original scoring.** Player 2's missile hits are handed to the game's own logic, so explosions, sounds and points
  are the original ones. In co-op the port draws its own status bar: in Team one score for the team, in Rivals
  each player's own score in their half of the bar.
- **Shared speed.** Either player can speed up; the river only slows down when nobody is accelerating.
- **Fuel.** In Team both jets share one tank, and running out brings both down. In Rivals each player has their own
  tank and refuels it by flying over fuel depots; running dry costs only that player a life.
- **Separate lives** (3 reserve lives each). Game over only when both players are out of lives.
- **The survivor carries on.** When one player crashes while the other is still flying, the level does not restart:
  the survivor takes over the main jet where they were flying, and the other player explodes and comes back next to
  them after a moment, blinking and invulnerable for 2 seconds. The level restarts only when both are down.
- Works with run-ahead and save states.

Outside co-op, both key sets (WASD and arrows) control the single jet.

## Requirements

- Windows 10/11 64-bit and a GPU with OpenGL 3.3 or newer
- Your own copy of **River Raid (Activision, 1982)** for the Atari 2600, NTSC, as a 4 KB `.a26` / `.bin` dump
- Recommended dump: MD5 `393948436d1f4cc3192410bb918f9724`. Other dumps run in plain mode (no co-op)

## Installing

1. Download `RiverRaidDefinitiveHDPC-v1.1-win64.zip` from the Releases page and extract it.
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

- Co-op: the simulated jet's missile flies straight (the original one is guided on difficulty B).
- Save states do not store all of the co-op state (player 2's score and lives are only partly restored).
- The HD renderer (MSAA, frame interpolation above 60 Hz, HD texture packs) and mods are not done yet: these options
  are shown greyed out in the menu. Widescreen fill and FXAA already work in the standard renderer.
- Only the NTSC dump is recognized; PAL dumps are not supported yet.

Full list, progress log and plans (in Portuguese): [docs/ROADMAP.md](docs/ROADMAP.md).

## Roadmap

1. Co-op: guided missile for the simulated jet, co-op state in save states.
2. 1 Player Escort mode (wingman).
3. HD renderer: MSAA, frame interpolation and HD texture packs (`texture` folder).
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

Created from scratch: the Atari 2600 core, the co-op layer, the renderer and the launcher.

### Built with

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

# Technical notes

## Source layout

```
src/core/      emulation core, no dependencies (MIT)
  cpu6502.*    6507 CPU; one bus access = one cycle (dummy reads included)
  tia.*        TIA video/collisions/audio; stepped per color clock; per-pixel layer mask
  riot.h       6532 RAM/timer/ports
  atari2600.*  bus, WSYNC/RDY, PC hooks, save states
  rom.*        MD5, ROM normalization and validation
  palette.*    procedural NTSC palette
src/app/       SDL3 + OpenGL 3.3 + Dear ImGui frontend
  app.*        window, main loop, launcher/game flow, hotkeys
  game_session.*  console port mapping, frame crop/convert, save-state files
  renderer.*   present shader (filters, CRT), aspect/integer scaling
  audio.*      SDL3 audio stream, DC blocker, low-pass
  input.*      action bindings (keyboard/mouse/gamepad), rebinding capture
  config.*     riverraid.ini
  i18n.*       English / Portuguese strings
  ui.*         launcher, pause menu, settings tabs, overlay
tools/         rr_headless (automated testing)
```

## Timing model

* NTSC: 3.579545 MHz color clock, CPU = clock/3, 228 color clocks (76 CPU cycles) per line.
* Each CPU bus access first advances the machine by one cycle (3 TIA clocks + 1 RIOT tick) and
  then performs the access, so register writes land at the end of the instruction's last cycle.
* WSYNC halts the CPU until the next line starts. If the write completes exactly at the end of a
  line, the CPU resumes immediately (River Raid's score loop is exactly 76 cycles and relies on it).
* River Raid outputs 264 lines per frame, so it runs at about 59.5 Hz. The frontend measures the
  real rate and runs a fixed-timestep loop at that rate, adjusted by ±0.5% to keep the audio queue
  near its target.

## Object positioning

`RESPx` during HBLANK places players at pixel 3 and missiles/ball at pixel 2; during the visible
part the object starts 5 pixels (players) or 4 pixels (missiles/ball) after the beam. `HMOVE`
applies the signed motion registers immediately (positive values move left) and, when strobed
during HBLANK, blanks the first 8 pixels of the line (the "HMOVE bars").

## River Raid RAM map (zero page)

Used by the enhancement and co-op layers. Addresses are facts about the ROM's memory use; the
descriptions here are our own.

| Address | Meaning |
|---|---|
| $80 | game variation: 0 = one player, 1 = two players |
| $82 | frame counter (decrementing) |
| $84 | last joystick value |
| $89 | playfield state flags (island) |
| $8B / $8C | scroll offset into the first displayed block (coarse / fine) |
| $8D | bridge explosion timer |
| $8E–$93 | per-block flags (6 blocks on screen): road, PF color, enemy moving/patrol, PF collision |
| $94–$99 | per-block object coarse X |
| $9A–$9F | per-block object NUSIZ / reflect / fine X |
| $A0–$A5 | per-block object shape id (0–3 explosion, 4 plane, 5–6 helicopter, 7 ship, 8 bridge, 9 house, 10 fuel) |
| $A6–$AB / $AC–$B1 | per-block playfield pattern pointers |
| $B2 | player missile Y |
| $B3 | player jet X |
| $B4 / $B5 | jet X speed / scroll (Y) speed |
| $B7 / $B8 | fuel (displayed high byte / low byte) |
| $B9 | block number inside the current section |
| $BD–$C1 | current player: level, saved random seeds, lives pointer |
| $C2–$C5 | other player's saved state (two-player games) |
| $C6 | game mode: 0 running, $FF game over, 1–48 intro scroll |
| $CD–$D8 | score digit pointers (current player); the score is kept only as display pointers |
| $DD–$E7 | other player's score pointers; some bytes reused per frame as kernel temporaries (hit enemy index, crash flags) |
| $E8 | block index of the enemy the jet collided with |
| $E9 / $EA | 16-bit random generator state |
| $EF | jet color |
| $F4 | current player (0/1) |
| $F5 | missile X |
| $F8–$FB | sound state |

Collisions are detected by the TIA hardware once per displayed block and stored as block indices,
which the game logic consumes after the frame. That is the natural place to inject the second
jet's hits in co-op.

### Co-op hook points (4K ROM offsets, run before the instruction)

| Offset | Instruction read | Co-op use |
|---|---|---|
| $06B3 | load of the hit-enemy index ($E2) | inject the overlay jet's missile hit |
| $05F3 | load of the collided-enemy index ($E8) | ROM jet hit an enemy/bridge while the partner flies: swap pilots, the enemy still explodes |
| $062D | load of the bank-crash flag ($E4) | ROM jet hit the bank while the partner flies: swap pilots |
| $05AB | load of the lives pointer ($C0) before a new jet | point it at the lives of the pilot who continues (0 = game over) |

The per-scanline block tag ($DE sampled after each CPU step, `Tia::frameLineTag`) maps a screen row
to the object block drawn there, so software collisions can name the object they touched.

## Save-state format

`save/states/slotN.rrstate`: magic `RRPCST01`, the 32-character MD5 of the ROM, a 32-bit length,
then the core blob (CPU, RIOT, TIA registers and in-progress frame). States from another ROM dump
are rejected, and a state is validated on a scratch machine before it is applied.

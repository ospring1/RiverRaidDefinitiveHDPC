# Modding (planned)

Mods will live in `mods/<name>/` with a `mod.json` manifest. Planned capabilities:

* In-memory ROM/RAM patches applied at load time (the ROM file on disk is never modified).
* Hooks: difficulty tweaks, starting bridge, random seed, palette overrides.
* Optional Lua scripting for gameplay changes.

Status and design notes are tracked in [ROADMAP.md](ROADMAP.md) (phase 5).

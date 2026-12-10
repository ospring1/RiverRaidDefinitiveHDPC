# HD texture packs (planned)

Texture packs will live in `texture/<pack>/` and are used by the Enhanced HD renderer.
Planned layout:

```
texture/my-pack/
  pack.json        name, author, version, scale
  jet.png          player jet
  helicopter_0.png helicopter_1.png
  ship.png  plane.png  bridge.png  house.png  fuel.png
  explosion_0.png ... explosion_3.png
  digits.png       HUD digits
```

Sprites are matched by the game's internal object ids, so packs work without any game data being
redistributed. Status: see [ROADMAP.md](ROADMAP.md) (phase 4).

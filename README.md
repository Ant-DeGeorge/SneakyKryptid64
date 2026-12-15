# Sneaky Kryptid 64

A 3D rail-shooter remake of **Sneaky Kryptid: Kryptids in Space** for the Nintendo 64 / ModRetro M64.
Built with [libdragon](https://github.com/n64brew/libdragon) (preview branch) and [Tiny3D](https://github.com/HailToDodongo/tiny3d).

This is a separate game from the Game Boy Color original. It reuses the story, crew, bounty system and bosses; the code and art are new.

## v0.1 prototype

- Third-person rail flight through a space lane: the Sneaky Kryptid ship flies into the screen.
- Saucer waves that fly in, hover and fire green orbs. Shoot the orbs down, or barrel-roll through them.
- Red elite saucers (every 4th wave) fire orb pairs.
- Boss: the **Space Kraken**. Its orb fans get faster below half health, and every 4th attack is a ring of big orbs that take 3 hits each.
- **CADET** (easy, 6 hearts, slower orbs) and **HUNTER** (hard, 3 hearts).
- Bounty score: saucer 250, elite 600, orb 50, deflect 25, Kraken 26,000.
- All models are procedural placeholder geometry (`src/mesh.c`). Swap them for Blender/glTF models later.

## Controls

| Input | Action |
|---|---|
| Stick / D-pad | Fly |
| A (hold) | Twin lasers |
| B / Z / R | Barrel roll (brief invulnerability, deflects orbs) |
| Start | Start / pause |
| Stick or D-pad left/right on title | Choose CADET / HUNTER |

## Build (WSL Ubuntu)

Requires the libdragon toolchain, libdragon on the `preview` branch, and Tiny3D installed into `$N64_INST`:

```bash
cd ~/n64
git clone https://github.com/<you>/SneakyKryptid64.git
cd SneakyKryptid64
make
```

The output is `SneakyKryptid64.z64`. Run it in [ares](https://ares-emu.net) with **Homebrew Mode** on.

## Layout

```
src/main.c   game loop, states, player, enemies, boss, HUD
src/mesh.c   tiny mesh builder + procedural placeholder models
src/mesh.h
Makefile
```

## Roadmap

- Real models from Blender + Fast64 (ship, crew portraits, cryptids).
- Music and SFX (Frostbite Circuit-inspired soundtrack).
- Comm-box story beats with the crew.
- Capture / kill / flee boss outcomes.
- Missions 2–6 (Wendigo, Jersey Devil, Flatwoods, Graul's rival crew).
- Cel-shading / outlines (Tiny3D examples 13 and 14).

© 2026 Anthony DeGeorge. All rights reserved.

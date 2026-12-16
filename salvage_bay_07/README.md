# Sneaky Kryptid 64: Salvage Bay 07 (N64 demo)

One complete, playable level for the Nintendo 64. It is a native libdragon + Tiny3D ROM,
not a web port. It combines the work from three earlier efforts:

| From | What it brings |
|---|---|
| **N64-style Blender characters** | Graul, Redcap, Leshy and Jackalope rigs and clips; the v0.2 Bay 07 asset kit (level chunks, props, lift, airlock, crates, cages) |
| **Blender plugin setup** | The Fast64 material pipeline (`add_fast64_extras.py`), the libdragon RDK + Tiny3D toolchain from `native_test`, and the asset sweep's performance findings |
| **Sneaky cryptids game story** | The GOODWILL contract, the briefing, the after-action bill, the caged critters, the Leshy incident and the "one lid is open" stinger. Gameplay tuning comes from the browser prototype (`index.src.html`) |

`SK64_SalvageBay07.z64` is the release ROM (1.8 MB).

## How to play

Use [ares](https://ares-emu.net) v140 or newer. Turn on **Settings > Options > Homebrew Mode**, then load the `.z64`.
On real hardware, use an EverDrive or SummerCart64.
It needs no Expansion Pak.

A browser version isn't possible. Tiny3D uses its own RSP microcode, which needs a low-level RSP and an accurate RDP.
We tested EmulatorJS 4.2.3 with both of its N64 cores: `parallel_n64` (angrylion + cxd4) showed only a black screen, and `mupen64plus_next` crashed.
The earlier three.js prototype (`M64/Claude/index.html`) is still the browser version.

| Input | Action |
|---|---|
| Stick | Run (Graul walks when the stick is pushed only part way) |
| A | Jump (hold to jump higher; there is a short grace window after running off a ledge) |
| B | Flail swing. Knocks out stunned Redcaps, smashes cages, and hurts the Leshy |
| Z | Blaster. Stuns Redcaps and staggers the Leshy, using 25 energy that recharges |
| C-left / C-right | Rotate the camera |
| C-up / C-down | Zoom the camera in or out |
| R or L | Re-centre the camera behind Graul |
| Start | Pause (Resume / Restart contract / Quit to title) |

## The contract

GOODWILL pays 4,500 cr for three gold crates from Survey Lot 7. Bring them back through the airlock.

1. **Crate 1** is on the pump island in the middle of the coolant pond. Fall into the coolant and you are pulled out at your last safe spot, minus one paw.
2. **Crate 2** is on the high catwalk. Take the stairs on the left, or ride the freight lift.
3. **Crate 3** is on the raised deck on the right. Jump the steps.
4. Five **Redcaps** guard the bay. Blast one to stun it, then flail it.
5. Three **Jackalopes** are caged around the bay. Freeing them isn't in the contract, but Graul frees them anyway, and they ride on his pack.
6. Picking up the third crate cuts the power. The **Leshy** drops off the gantry. It hunts you, winds up, and lunges. A blaster hit staggers it and a flail hit hurts it, double damage while it's staggered. You can drive it off (+2,000 cr) or simply run for the airlock.
7. The **after-action bill** itemises pay, damage and bonuses. Then comes the stinger.

## Technical notes

- 320x240, 16-bit, triple-buffered, with VI anti-alias and de-dither. **Locked at 30 FPS.** All three crate routes held 30 FPS on every sample in ares.
- **Lighting:** RSP point lights cost about 8 ms per frame here. Instead, each object's ambient colour is computed on the CPU from the nearby work lamps or the emergency beacon. The level uses ambient plus one directional light, and lanterns, screens and eyes are self-lit (N64_Glow).
- **Skinned budget** (from the asset sweep): characters outside the view frustum are skipped. Caged Jackalopes beyond 18 m aren't drawn. At most 4 skinned characters are drawn besides Graul: the Leshy first, then the nearest Redcaps.
- **Camera:** the boom is ray-cast against camera-blocking boxes padded by 0.4 m. When something is in the way, the camera first tries to crane up over it, and only pulls in if that fails. It has a hard minimum distance of 1.9 m, and when the boom gets short (Graul running at the lens or backed against a wall) it lifts over his head. As a last guard, Graul isn't drawn if the eye ever ends up inside him.
- **Animation:** clips are sampled in steps of at most 1/60 s. At 30 FPS, a single 1/30 s step could jump past a short clip's last keyframe and trigger a Tiny3D divide-by-zero.
- **Audio:** 32 kHz mixer. Music streams from the cart and is VADPCM-compressed. Sound effects are uncompressed and panned by screen side. Everything was synthesised for this demo by `tools/gen_audio.py`.
- Rumble Pak is supported (jolts when Graul is hurt or knocks out a Redcap).

## Build

The toolchain is identical to `native_test` (see `toolchain_versions.txt` there):
libdragon RDK preview (`n64brew/libdragon`, realitydevkit preview, 69b2092) and Tiny3D a01244a, with mips64-elf-gcc 16.2.

```bash
export N64_INST=/path/to/libdragon-install
export T3D_INST=/path/to/tiny3d        # default: ~/n64dl/tiny3d
make                                   # -> SK64_SalvageBay07.z64
```

Generated sources are checked in. To regenerate them:

```bash
python3 tools/gen_level.py   # src/level_data.h from assets_v02/Bay07_placements.json + Bay07_collision_boxes.json
python3 tools/gen_audio.py   # assets/audio/*.wav (numpy)
python3 tools/gen_sprites.py # assets/sprites/*.png (Pillow)
```

The GLBs in `assets/models` are the v0.2 exports after `add_fast64_extras.py`, and convert with `gltf_to_t3d --base-scale=64`.

### Test builds

| Command | Build |
|---|---|
| `make AUTOPLAY=1` / `2` / `3` | Input-only autopilot that plays the whole contract with the deck, catwalk or pond crate last. It logs state changes over ISViewer |
| `make AUTOPLAY=4` | Walks into the coolant (dunk and respawn) |
| `make AUTOPLAY=5` | Camera torture test (sprints at the lens into the back wall) |
| `make AUTOPLAY=6` | Stands at spawn (the worst view, for profiling) |
| `make AUTOPLAY=n TRAILER=1` | Footage build for trailers: no HUD, Graul can't be hurt, and the menus are held longer |
| `make SHOW_FPS=1` | FPS overlay plus per-frame CPU timings on ISViewer |
| `make PERF=n` | Profiling switches (4 = skip the level, 16 = skip skinned characters, 32 = skip shadows, coolant and particles) |

Run `rm -rf build/src` between variant builds, because `make` doesn't notice changed `-D` flags.

## Layout

```
src/main.c      boot, main loop, 30 FPS lock, autopilot hooks
src/game.h      shared types and state
src/engine.c    animator (cross-fade), audio, input
src/world.c     collision, Graul, Redcaps, Leshy AI, crates, cages, lift, camera, particles
src/render.c    model loading, rspq blocks, culling, per-object lighting, shadows, stinger scene
src/ui.c        splash, title, briefing, HUD, pause, suit breach, bill, stinger
src/bot.c       autopilot routes (AUTOPLAY builds only)
src/level_data.h generated from the Bay 07 placement and collision JSON
tools/          generators for level data, audio and sprites
assets/         models (GLB), audio (WAV), sprites (PNG), fonts (TTF and licences)
docs/screenshots captured from the ROM in ares
```

## Known issues

- **WardHatch** (on the airlock bunker) is baked into `Bay07_Dressing`, and its plate faces the wall, as the asset sweep found. It needs a fix in `Props_P1_P2.blend` and a re-export.
- Graul's one-keyframe `Jump` clip isn't used. The demo uses JumpTakeoff, JumpAir and JumpLand.
- Frame rates were measured in ares, which approximates RSP timing and doesn't model RDP fill time. Confirm on real hardware before calling the 30 FPS lock final.

## Credits

Game design, story, characters and models: Anthony DeGeorge.
Code, audio and UI art: written for this demo.
Fonts: *Press Start 2P* by CodeMan38 (SIL OFL 1.1) and *Luckiest Guy* by Astigmatic (Apache 2.0). The licences are in `assets/fonts/`.
Built with [libdragon](https://github.com/DragonMinded/libdragon) and [Tiny3D](https://github.com/HailToDodongo/tiny3d).

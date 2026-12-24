# Battle Zone Rampage (BZR)

A fast 2D arena shooter for Windows. Play solo against bots, practise in training mode, or
play with up to four people over a LAN. It is built with C++20, SFML 3.0.0 and TGUI 1.10.

![Engine](https://img.shields.io/badge/engine-SFML%203.0.0-blue) ![UI](https://img.shields.io/badge/UI-TGUI%201.10-blue)

---

## Contents

1. [Features](#features)
2. [Controls](#controls)
3. [Building](#building)
4. [Running](#running)
5. [Multiplayer (rooms on your Wi-Fi)](#multiplayer-rooms-on-your-wi-fi)
6. [Project layout](#project-layout)
7. [Testing and profiling](#testing-and-profiling)
8. [Configuration files](#configuration-files)
9. [Dependencies and licences](#dependencies-and-licences)
10. [Known limitations](#known-limitations)

---

## Features

**Movement and physics**
- The simulation runs at a fixed 120 Hz, and rendering interpolates between ticks, so it plays the same at any frame rate.
- Collision is tile-grid based and resolves to contact. It handles one-way platforms and moving platforms that carry their riders.
- Movement includes:
  - acceleration and friction tuning;
  - coyote time and a jump buffer;
  - variable jump height;
  - a jetpack (hold Jump in the air) with a fuel gauge;
  - dash with a cooldown;
  - fast-fall;
  - knockback.
- Jump pads, moving platforms, explosive barrels and an acid hazard are placed from the map's `entities` object layer.

**Weapons.** Five weapons, all tunable:

| Weapon | Behaviour |
|---|---|
| Pulse Rifle | Automatic, fast projectiles; the starting weapon with infinite reserve. |
| Scatter Cannon | Pellet spread with heavy knockback. |
| Rail Lance | Slow-firing hitscan beam that pierces through fighters. |
| Thumper Rockets | Splash damage; rocket jumping is possible. |
| Bouncer Launcher | Grenades that bounce, then detonate on a timer or on impact. |

- Every fighter also carries hand grenades.
- The game has reloads, magazine sizes, spread, self-recoil, knockback and camera kick.

**Specials.** Choose one per match in the loadout:

| Special | Effect |
|---|---|
| Aegis Shield | Blocks 70% of damage and knockback for 3.5 s. |
| Phase Cloak | Near invisibility for 5 s; firing reveals you briefly. |
| Gravity Well | A thrown singularity that pulls enemies in, then implodes. |
| Pulse Scan | Reveals enemies on the minimap; marked enemies take 15% more damage. |
| Adrenaline | Heals over time and boosts speed and fire rate. |

**Pickups**
- Health and armour.
- Weapon pickups.
- Overdrive (damage), Haste and Regen power-ups.
- Timed supply drops, announced on the HUD.

**Game modes**
- Free-for-All.
- Team Deathmatch: 2v2 online, with bots filling the teams.
- Duel (1v1).
- Training: no XP; for practising.
- Time and score limits are configurable.

**AI**
- Four bot difficulty levels: Easy, Normal, Hard and Insane.
- Difficulty scales reaction time, aim error, tracking speed, dodging, weapon choice and ability use.
- Bots navigate with A* over a grid graph that accounts for jetpack flight, and check line of sight before firing.
- They collect pickups, retreat when outmatched, strafe while in range and use their specials.

**Maps.** Two maps are loaded from the Tiled JSON files in `assets/maps/`:
- **Skyreach Ruins** (`mapu.json`), with jump pads, moving platforms, barrels and acid.
- **Highland Outpost** (`mapwu.json`).

**LAN multiplayer with room codes**
- Hosting creates a room with a random 6-digit code. Players on the same Wi-Fi or LAN join by typing the code; no IP addresses are needed.
- The room is found by UDP broadcast on port 53001. The code is checked again when a player connects, so it also works as the room's password.
- The server is authoritative and listens on TCP port 53000.
- Matches hold up to four players; empty slots can be filled with bots.
- Prediction and smoothing:
  - The client predicts its own movement and reconciles it against the server's acknowledged input.
  - Remote players are interpolated about 100 ms in the past, which removes jitter.
  - Corrections are smoothed so they don't snap.
- In the lobby you can pick a team, and the host chooses mode, map, time limit, score limit, bot count and bot skill.
- The protocol is versioned and validated: malformed or hostile packets are rejected, and a gameplay-tuning hash is checked when a client joins.

**Presentation**
- Rendering:
  - tile chunks are baked into vertex arrays;
  - background parallax;
  - a pooled particle system with alpha and additive layers;
  - a smoothed camera with look-ahead and trauma-based screen shake.
- Character animation: squash and stretch, bobbing and tilt. Weapons are drawn procedurally.
- HUD:
  - health, armour and fuel;
  - weapon slots and ammo;
  - ability cooldown rings;
  - score and timer;
  - kill feed;
  - minimap;
  - damage-direction indicators;
  - hit markers;
  - floating damage numbers;
  - a scoreboard on Tab;
  - a low-health vignette.
- A redesigned TGUI interface covers the main menu, solo and training setup, the multiplayer host and join screens, the lobby, settings, profile, about, pause and results screens.
- Audio:
  - separate Master, Music, Effects and UI volume controls;
  - positional (panned and attenuated) sound effects;
  - priority-based voice management;
  - music crossfades between the menu and battle tracks.

**Progression**
- XP and levels.
- Lifetime statistics.
- 18 achievements.
- A history of the last 25 matches.
- Everything is stored in `profile.json`.

**Input**
- Keys can be rebound in Settings → Controls, with primary and secondary bindings.
- Gamepads are supported (XInput layout, see below).
- Optional aim assist applies to gamepads only.

## Controls

| Action | Keyboard / mouse (default) | Gamepad |
|---|---|---|
| Move | A / D (or ← / →) | Left stick |
| Jump / jetpack (hold in air) | W or Space | A |
| Drop through platform / fast-fall | S or ↓ | Left stick down |
| Aim | Mouse | Right stick |
| Fire | Left mouse | Right trigger |
| Special ability | Right mouse or E | Y |
| Dash | Left Shift | B |
| Throw grenade | G or middle mouse | LB |
| Reload | R | X |
| Next / previous weapon | X / Q, mouse wheel | RB (next) |
| Select weapon | 1 – 5 | — |
| Scoreboard | Tab | — |
| Pause / menu | Esc | — |

All keyboard and mouse bindings can be changed under **Settings → Controls**. In the rebind
prompt, Backspace clears a binding and Esc cancels.

## Building

### Requirements

- Windows 10 or 11, 64-bit.
- **MinGW-w64 GCC 14.2.0**, the same build that SFML 3.0.0's prebuilt binaries target. `g++` and `mingw32-make` must be on `PATH`.
- **CMake ≥ 3.22**.
- Prebuilt SDKs unpacked under `libs/`. This folder is not committed:

```
libs/
  SFML-3.0.0/      # SFML-3.0.0-windows-gcc-14.2.0-mingw-64-bit
  TGUI-1.10/       # TGUI 1.10 built for the same compiler and SFML 3
```

Other install locations can be passed with `-DBZR_SFML_DIR=...` and `-DBZR_TGUI_DIR=...`.

### Build

```bat
build.bat
```

or manually:

```bat
cmake -S . -B build\rel -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build\rel -j 8
```

The build produces the following in `bin\`; the SFML, TGUI and MinGW runtime DLLs are copied next to them automatically:

| File | Purpose |
|---|---|
| `bzr.exe` | The game. |
| `bzr_tests.exe` | Automated tests. |

Optional tool:

```bat
cmake --build build\rel --target bzr_wav2ogg   # WAV -> OGG encoder used for the music
```

## Running

Run `bin\bzr.exe`. The game finds `assets/` by walking up from the executable's folder, so it
works from `bin\` or from the project root.

Command-line options, used for automated testing:

| Option | Meaning |
|---|---|
| `--smoke [seconds]` | Visits every menu screen, plays a bot-piloted match, saves screenshots to `screenshots/`, logs frame-time statistics and exits. |
| `--smoke-net [seconds]` | Same, but hosts a LAN server, joins it, and plays a networked match. |
| `--map N` | Map index for smoke runs: 0 = Skyreach Ruins, 1 = Highland Outpost. |
| `--mode ffa\|tdm\|duel\|training` | Game mode for solo smoke runs. |
| `--uncapped` | Disables V-Sync and the FPS cap for the run, to measure raw frame cost. |

Smoke runs never write `settings.cfg` or `profile.json`.

## Multiplayer (rooms on your Wi-Fi)

1. **Host:** open **Multiplayer**, choose the match settings and press **Host Game**. The lobby
   shows your **room code**, for example `ROOM CODE 605 865`. Tell it to your friends.
   - Windows Firewall may ask for permission the first time. Allow it on **private networks**,
     or other players won't find the room.
2. **Join:** open **Multiplayer**, type the 6-digit code under **Join a Game** and press **Join**.
   The game searches your network for that room and connects to it.
   - Every player must be on the same Wi-Fi or LAN as the host.
   - Some networks block broadcasts, such as guest Wi-Fi with "client isolation". If the room
     isn't found, also type the host's IP address in the optional **Host IP** box. The code is
     still required.
   - To test on one PC, run two copies of the game: one hosts, the other joins with the code.
3. **Lobby:** each player chooses a team (in TDM). The host sets mode, map, limits and bots, then presses **Start Match**.
   - Up to 4 human players can join. Bots fill the remaining slots, as the host sets.

**Ports.** The game uses TCP **53000** for the game itself and UDP **53001** for finding rooms.

All players need the same game build: the join handshake checks the protocol version, the room
code and the gameplay-tuning hash. The server runs on its own thread inside the host's game. That one
thread owns the sockets, the lobby and the simulation.

## Project layout

```
src/
  core/    JSON parser, logging, RNG, maths, settings
  sim/     Pure simulation, no graphics or audio: tile map, physics, movement,
           weapons and abilities (World), navigation (A*), bot brain, tuning, map catalogue
  net/     Protocol (versioned, validated), Connection (send queue),
           Server (authoritative, single-threaded), NetClient (prediction feed)
  client/  Assets, Audio, Input and bindings, Camera, Particles, MapRenderer,
           WorldRenderer, HUD, GameSession (local or networked)
  ui/      TGUI theme and widget factories
  app/     App state machine and all screens (App.cpp, AppScreens.cpp), Profile
tests/     Unit, soak and loopback-network tests (bzr_tests.exe)
tools/     gen_audio.py (procedural SFX and music), wav2ogg.cpp
assets/    maps, sprites, backgrounds, fonts, audio
docs/      ROADMAP.md: audit findings, architecture decisions, status
legacy/    The original pre-overhaul sources, kept for reference and not built
```

## Testing and profiling

```bat
bin\bzr_tests.exe
```

The test binary runs 25 tests:

| Suite | Covers |
|---|---|
| Core | JSON parsing and limits, RNG, settings round trip and clamping, tuning hash |
| Sim | Physics (landing, no wall penetration under random motion, ray casts), navigation, jump, jetpack and fuel, one-way and moving platforms, real map load, rocket jumping, TDM friendly fire and team scoring, pickups, and a 5-minute 8-bot soak test |
| Net | Snapshot encode/decode round trip, truncation fuzzing of every message, hostile values (NaN, oversized counts), a real loopback server on port 53917 with two clients, and room codes (parsing, discovery by code, wrong-code rejection) |

The loopback test covers handshake, duplicate names, a tuning-hash mismatch, a match start,
moving under prediction, acks, disconnects and a clean shutdown.

For performance, use `--smoke` and `--smoke-net`. They log average, 99th-percentile and
maximum frame times to `bzr.log`. In-game, the corner of the HUD shows FPS, frame time and, online,
network throughput. Turn it on or off with **Settings → Gameplay → Show FPS counter**.

## Configuration files

| File | Contents |
|---|---|
| `settings.cfg` | Video, audio, controls and gameplay settings, written by the Settings screen |
| `profile.json` | Player name, XP, statistics, achievements and match history, saved atomically |
| `bzr.log` | Log of the last run |
| `assets/config/gameplay.json` (optional) | Overrides any tuning value |

`gameplay.json` mirrors the tuning field names, for example:

```json
{ "move": { "runSpeed": 430, "jumpSpeed": 760 },
  "weapon": { "rail": { "damage": 90 } } }
```

LAN players must all use the same overrides, because the tuning hash must match.

## Dependencies and licences

| Component | Licence |
|---|---|
| [SFML 3.0.0](https://www.sfml-dev.org/) | zlib/png |
| [TGUI 1.10](https://tgui.eu/) | zlib |
| Tuffy font (`assets/fonts/tuffy.ttf`) by Thatcher Ulrich | Public domain (distributed with SFML's examples) |
| All sound effects and both music tracks | Original, generated by `tools/gen_audio.py`, released as CC0 |
| Character, tile, background and UI art | The project's own art, as received |

No other third-party code is used. The JSON parser, networking protocol and audio generation
are all part of this repository.

**Assets of unclear provenance.** These are in the repository but are **not used** by the
game. Check their licence before shipping, or delete them:
- `assets/fonts/arial.TTF`: Microsoft's Arial, which is not redistributable.
- `assets/background/static.jpg`: carries an "Adobe Stock" watermark.
- `assets/background/Free-Space-Shooter-Game-GUI.jpg`.
- The six original sound effects in `assets/audio/sfx/`: `botdie`, `bothit`, `botshoot`, `playerdie`, `playerhit`, `playershoot`.

`assets/background/gmbg.jpg` is the menu backdrop from the original project. Its source is
not recorded.

## Known limitations

- **LAN play, including finding rooms by code, has only been tested on one machine,** over
  loopback. Discovery assumes the usual home network (a /24 subnet). On unusual networks, use
  the optional Host IP box. Latency over a real network depends on that network. Prediction hides your own
  movement delay, but hits are decided by the server, without lag compensation or rewind.
  Fast targets can therefore feel slightly behind at high ping. Rooms only work on the local
  network: there is no internet play and no NAT traversal.
- **Prediction is approximate in some cases.** The client re-simulates its own movement.
  Moving platforms, knockback and abilities applied by the server are corrected by
  reconciliation and smoothing, not predicted.
- **Gamepad support was written against SFML's XInput mapping but not tested with physical
  hardware.** The gamepad has no pause button; use Esc.
- **No rollback or recovery for a host that leaves.** If the host quits, the match ends for everyone.
- **Windows-only build scripts.** The code is portable C++20 and SFML, but only the MinGW
  build has been tested.

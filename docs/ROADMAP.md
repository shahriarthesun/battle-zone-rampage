# BZR Overhaul — Audit & Roadmap

This file records what the audit found in the original project and the plan that
drove the overhaul. It is kept up to date as work lands (see the status column).

## 1. Original architecture (as received)

* `src/gameplay/` — 20 `.cpp` files, ~4,100 lines, no build system (only a VS Code
  "build active file" task that cannot build a multi-file project).
* `main.cpp` — TGUI menu window; `runSinglePlayer()` opens a **second** window and
  runs a variable-timestep loop with bots, medkits, timer.
* `Player`, `Bot`, `Bullet`, `MedKit` — entity classes mixing simulation, input,
  rendering and audio.
* `MapLoader` — Tiled JSON loader built on `tileson.hpp`.
* `Server` / `Client` — TCP 53000; client-authoritative positions, server-side
  bullet simulation, 3–5 detached threads per server.
* 10 TGUI screen classes, each loading its own copy of the menu background.

## 2. Problems found

| # | Area | Problem |
|---|------|---------|
| 1 | Build | `tileson.hpp` is not in the project or toolchain — the project cannot compile. No CMake/Makefile. |
| 2 | Net | Server data races: `playerStates`, `activeBullets`, `clients` mutated from 3+ threads without (or with inconsistent) locking → crashes. |
| 3 | Net | Detached threads loop `while(true)` capturing `this`; `stop()` cannot stop them → use-after-free when the server object dies. |
| 4 | Net | `handleClient` spins on a non-blocking socket with no sleep → 100 % CPU per connected client; accept loop also spins. |
| 5 | Net | Client-authoritative positions (trivially cheatable). Texture ID sent as a second `ClientSetName` packet that the server reads as a string. |
| 6 | Net | `shouldBroadcast` computed once per thread start, so state broadcast is effectively random. |
| 7 | Net | Client receive thread is detached and references a stack object → use-after-free on exit; `status` read uninitialised; disconnect never detected. |
| 8 | Perf | Client constructs a `Player` (texture load from disk + 100-attempt random spawn search over 3,084 tiles) **for every remote player every frame**, and loads the font from disk 4× per frame. |
| 9 | Perf | All collision is linear scans over every solid tile (3,084 rects) per entity per axis per frame; bullets the same. |
| 10 | Perf | `bullet.png` is a 3500×3500 texture (≈49 MB of VRAM decoded) drawn at 12 px. |
| 11 | Bug | `AStar::findPath` reconstructs via `cameFrom[goal]` even when the goal was never reached → default `(0,0)` chain → **infinite loop / hang** when the player is unreachable. |
| 12 | Bug | `MedKit` stores its texture by value and is kept in a `std::vector`; reallocation leaves the sprite pointing at a moved-from texture (dangling pointer). |
| 13 | Bug | Dead bots are never revived (`spawn` does not reset `isAlive`/`health`); new bots are appended forever → unbounded vector growth. Bot bullets are never culled. |
| 14 | Bug | "New Game" recursively calls `runSinglePlayer` (stack growth) and keeps using the closed window. |
| 15 | Bug | Kill counting uses a function-`static` vector shared across matches. |
| 16 | Physics | Variable timestep, no clamping; collisions zero the movement instead of resolving to contact; `onGround` never set from tiles → no jumping; regen implemented twice with two clocks. |
| 17 | AI | Bots fly through the air with no gravity, shoot through walls, recompute full A* with `unordered_map` every 0.5 s. |
| 18 | UI | Main menu freezes while a match runs (second window, blocking call). Host "Start Game" runs the whole client synchronously inside a button callback. Player count never updates. |
| 19 | UI | `MultiplayerSetupScreen` is dead code; `std::stoi` on empty input throws. |
| 20 | Assets | `static.jpg` contains an "Adobe Stock" watermark (licensing problem) — no longer used. |

## 3. Architecture after the overhaul

```
src/
  core/    Json parser, logging, settings & profile persistence, RNG, math
  sim/     Pure simulation (no graphics/audio): TileMap, Physics, Weapons,
           Abilities, World (fixed 120 Hz tick), Navigation (A*), BotBrain
  net/     Protocol (versioned, validated), Connection (send queue),
           Server (single thread, authoritative), NetClient (prediction)
  client/  Assets cache, Audio, Input/bindings, Camera, Particles,
           WorldRenderer, Hud, GameSession (local or networked)
  ui/      Theme + all TGUI screens
  app/     App state machine (one window for menus and gameplay)
tests/     Unit, soak and loopback-network tests (bzr_tests.exe)
tools/     Asset generators (audio, sprites)
```

Key decisions:

* **One simulation for every mode.** `sim::World` runs solo matches directly and
  runs on the server for LAN matches. Rendering consumes a `ViewState` built from
  either the local World or interpolated snapshots.
* **Fixed 120 Hz simulation + render interpolation.** Frame-rate independent
  physics, smooth output at any refresh rate.
* **Server-authoritative LAN play.** Clients send inputs; the server simulates and
  sends 30 Hz snapshots. The local fighter is predicted and reconciled; remote
  entities are interpolated ~100 ms behind.
* **Grid-based collision.** Tile queries are O(1) per touched cell; DDA ray casts
  for bullets and line of sight.
* **No new third-party dependencies.** `tileson` is replaced by a small JSON
  parser; audio is generated by `tools/gen_audio.py` (original, CC0).

## 4. Roadmap & status

| Phase | Item | Status |
|-------|------|--------|
| 0 | Audit, baseline commit, build system (CMake + build.bat) | done |
| 1 | Core: JSON, settings, logging, RNG | done (unit tested) |
| 2 | Simulation: map, physics, weapons, abilities, pickups, hazards, modes | done (unit + soak tested) |
| 3 | AI: nav grid, A*, bot brain, 4 difficulties | done (soak tested) |
| 4 | Client: renderer, particles, camera, HUD, audio, input, gamepad | done (gamepad untested on hardware) |
| 5 | UI: theme and all screens, settings, rebinding, profile, results | done (screens smoke-tested; rebinding and resolution switching manually untested) |
| 6 | Networking: protocol, server, prediction, reconciliation, interpolation | done (fuzz + loopback tested; multi-machine LAN untested) |
| 7 | Progression: XP, levels, statistics, achievements, history | done |
| 8 | Tests, profiling (`--smoke`, `--smoke-net`, `--uncapped`), README, commits | done |
| 9 | Room system: 6-digit room codes, UDP LAN discovery (port 53001), code checked in handshake (protocol v3) | done (unit + loopback tested; multi-machine untested) |

### Measurements (Release, 1280x720, this development machine)

| Run | Avg frame | Avg FPS | p99 | Max |
|-----|-----------|---------|-----|-----|
| Solo FFA, 8 fighters, 120 FPS cap | 8.67 ms | 115 | 13.1 ms | 82 ms (single hitch) |
| TDM on Highland Outpost, uncapped | 2.04 ms | 490 | 5.6 ms | 44 ms |
| Duel, 120 cap | 8.59 ms | 116 | 11.2 ms | 42 ms |
| LAN host+client (loopback), 4 fighters, 120 cap | 8.57 ms | 117 | 11.2 ms | 31 ms |

* Simulation soak: about 81,000 ticks/s with 8 bots, about 670x real time at 120 Hz.
* Server tick cost: about 0.036 ms.
* Snapshot with 6 fighters: 559 bytes. At 30 Hz that is about 12 KiB/s per client.
* Loopback RTT: about 15 ms. This is the scheduling and snapshot cadence, not wire latency.

### Next steps

* Lag-compensated hit detection (server-side rewind) for higher-latency LANs.
* Host migration.
* More maps, and replacing the unused assets of unclear licence (see README).
* Profile the rare 40–80 ms frame hitch (one per run). It has not been traced yet; first-use loading of a texture or sound is the likely suspect.

Remaining limitations are listed in the README.

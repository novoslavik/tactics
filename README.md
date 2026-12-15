# Tactics (working title)

A short, finished turn-based squad tactics game in 3D, planned for Steam. Plain C++20 on
SDL3 + OpenGL 3.3, with no engine. Targets Windows first and Steam Deck / Linux second.

**Source is public for viewing. All rights reserved.** Third-party components are listed in
[THIRD_PARTY.md](THIRD_PARTY.md).

![Prototype: the test level with the squad's movement range](docs/screenshots/prototype.png)

## Status

Week 1 of the vertical slice: platform layer, 3D level from an ASCII map, camera, tile
picking, squad selection and movement with action points, HUD, synthesized music.

## Build & run

Needs CMake 3.24+, Ninja and a C++20 compiler (MinGW-w64 GCC on Windows:
`winget install BrechtSanders.WinLibs.POSIX.UCRT`). SDL3 is downloaded and built
statically on the first configure, which takes a few minutes.

```
cmake --preset release            # or: debug
cmake --build --preset release
ctest --preset release            # headless rules tests
build\release\tactics.exe
```

Environment variables:

| Variable | Effect |
|---|---|
| `TACTICS_NOVSYNC=1` | Run uncapped (benchmarking) |
| `TACTICS_SCREENSHOT=out.png` | Save the 90th frame as a PNG and quit |

## Controls

| Mouse & keyboard | Gamepad | Action |
|---|---|---|
| Left click | A | Move the selected unit / select a squad member |
| Tab | Y | Next squad member |
| WASD / arrows | Left stick | Pan |
| Q / E | LB / RB | Rotate the view 90° |
| Wheel, - / + | LT / RT | Zoom |
| Home | B | Center on the selected unit |
| Space / Enter | Start | End turn |
| M | | Music on/off |
| F11, Alt+Enter | | Fullscreen |
| Esc | View | Quit |

## Code layout

| File | What it does |
|---|---|
| `src/main_sdl.cpp` | SDL3 window, OpenGL 3.3 core context, keyboard/mouse/gamepad, fullscreen, main loop. |
| `src/platform.h` | The `Input` snapshot the game sees each frame. Keys are physical (scancodes). |
| `src/audio_sdl.cpp` | SDL audio stream that pulls samples from the synthesizer. |
| `src/music.cpp`, `src/title_theme.cpp`, `src/dsp.h` | Procedural soundtrack, carried over from Hex Realms (placeholder until the game has its own). |
| `src/gl.h/.cpp` | Self-contained loader for the ~45 OpenGL functions used. |
| `src/render.h/.cpp` | 2D batch renderer for UI and text; fonts baked with stb_truetype. |
| `src/render3d.h/.cpp` | Lit, vertex-colored meshes built in code; streamed highlight geometry. |
| `src/vecmath.h` | Vectors and 4x4 matrices. |
| `src/map.h/.cpp` | Rules: ASCII map parser, movement costs (AP), Dijkstra movement field, paths. No SDL/GL. |
| `src/game.cpp` | Camera, picking, units, orders, highlights, HUD. |
| `src/settings.cpp` | Settings file in the per-user folder SDL picks. |
| `data/maps/*.txt` | Levels. The legend is at the top of `src/map.h`. |
| `tests/map_test.cpp` | Headless tests for the rules. |

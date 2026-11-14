# Third-party components

All are free for use in a commercial game. Ship this list (or an equivalent credits screen)
with the game.

| Component | Version | License | Notes |
|---|---|---|---|
| [SDL](https://github.com/libsdl-org/SDL) | 3.4.18 | zlib | Downloaded by CMake, linked statically. No attribution required in the binary. |
| [stb_truetype](https://github.com/nothings/stb) | 1.28 (commit 9600522) | Public domain / MIT | `third_party/stb/stb_truetype.h` |
| [Barlow](https://github.com/jpt/barlow) font | 1.408 | SIL Open Font License 1.1 | `data/fonts/`; license text in `data/fonts/OFL.txt`, which must ship alongside the font files. |

The music synthesizer (`src/music.cpp`, `src/title_theme.cpp`, `src/dsp.h`) comes from the
author's own Hex Realms project.

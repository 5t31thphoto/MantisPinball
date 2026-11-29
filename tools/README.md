# PINMANTIS tools

Everything here runs on a PC. Nothing in `tools/` is compiled into the firmware.

## Tables (art + physics from one source)
`python3 tools/tables/pool.py` defines the BREAK SHOT geometry once and writes:
- `src/gen/pool_table.h`: colliders, pockets, flippers, lamps, and the pre-rendered deck as a JPEG in flash
- `tools/out/pool_deck.png`: preview of the baked 3D deck
- `tools/host/assets/pool_deck.rgb565`: the same image, decoded, for the PC harness

Needs Python 3 with numpy, scipy and Pillow.

## Fonts
`python3 tools/fontgen.py` writes `src/gen/fonts.h` (antialiased UI fonts and the 5x7 DMD font).

## PC harness
`tools/host/build.sh` then `tools/host/pinhost /tmp/out 30 1`

This runs the real engine and tables with scripted touches and an autoplay flipper, and writes every frame (PPM) plus `audio.wav`, the synthesized sound for the whole session. `tools/host/stubs/` lets you syntax-check `src/main.cpp` without the ESP32 toolchain.

## Brand
- `python3 tools/brand/mascotgen.py`: MantisCore mascot (`tools/brand/mascot.png`) -> `src/gen/mascot.h`
- `python3 tools/brand/wordmark.py`: dot-matrix PINMANTIS wordmark -> `website/img/wordmark.svg`

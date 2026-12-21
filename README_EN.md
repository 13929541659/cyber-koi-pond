# Cyber Koi Pond

[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)](LICENSE)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-6.1-red.svg)](https://docs.espressif.com/projects/esp-idf/)
[![MCU](https://img.shields.io/badge/MCU-ESP32--S3-orange.svg)](https://www.espressif.com/en/products/socs/esp32-s3)
[![Release](https://img.shields.io/github/v/release/13929541659/cyber-koi-pond?color=brightgreen)](https://github.com/13929541659/cyber-koi-pond/releases)

[中文](README.md) | **English**

Turn a 2.8" touch LCD into a **top-down koi pond**: lotus pads and two or three koi drifting over a teal water surface with animated caustics. Tap the screen to scatter food — the fish converge from different directions, open their mouths, suck the pellets in, and the loser of the scramble flicks its tail away.

Running on a **LCDWIKI ES3C28P** (ESP32-S3 / 2.8" 240×320 ILI9341V / FT6336G capacitive touch / 16 MB flash / 8 MB PSRAM), built with **ESP-IDF 6.1** — no Arduino core.

![Animated preview](images/preview.gif)

<sub>Every frame is produced by `tools/pond_scene_render.py`, a 1:1 Python port of the firmware drawing code (`main/pond.h`), rendered at 2× resolution. Not a screen recording.</sub>

## What this is

A fork-of-a-port: [Sparkadium/Digital-Aquarium](https://github.com/Sparkadium/Digital-Aquarium) (Glowtank, Waveshare ESP32-C6-LCD-1.47, Arduino) rebuilt on ESP-IDF and extended with a brand-new scene.

1. **A hand-written top-down koi pond scene (KOI POND), set as the default** — vector koi, lotus pads and flowers, ripples, and a feeding/contested-food state machine. No sprites, no textures: everything is drawn procedurally.
2. **Ported to the ES3C28P** — a small `esp_lcd` compatibility layer, FT6336G touch driver, landscape layout, double buffering with SPI DMA pushed from the second core.
3. **Touch interaction** — tap to feed, long-press for a sinking wafer, extra-long-press to switch scenes, double-tap to dim the backlight.

## Hardware

| Item | Value |
| --- | --- |
| Board | LCDWIKI ES3C28P |
| MCU | ESP32-S3, dual-core 240 MHz, 16 MB flash, 8 MB octal PSRAM |
| Display | 2.8" IPS 240×320, ILI9341V, SPI @ 40 MHz |
| Touch | FT6336G capacitive, I²C 0x38 |
| Orientation | Landscape 320×240 |

Pin map and wiring notes: [docs/HARDWARE.md](docs/HARDWARE.md).

## Build & flash

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM4 flash monitor
```

Prebuilt firmware is attached to the [latest release](https://github.com/13929541659/cyber-koi-pond/releases) (`koi-pond_v20.bin`, merged single image, flash at `0x0`).

```bash
esptool --chip esp32s3 -p COM4 -b 460800 write-flash 0x0 koi-pond_v20.bin
```

Build details and the problems hit along the way: [docs/BUILD.md](docs/BUILD.md).

## Controls

| Gesture | Action |
| --- | --- |
| Tap | Drop 5 pellets near the finger; koi rise to feed |
| Hold 0.55 s | Drop a sinking wafer |
| Hold 2 s, release | Switch to the next scene |
| Double tap | Toggle backlight (255 / 45) |
| BOOT button | Same as touch |

Taps are debounced by 380 ms so that a double tap never scatters food by accident.

## Scenes

| # | Theme | Content |
| --- | --- | --- |
| 0 | **KOI POND** (default) | Top-down ceramic bowl: kohaku / yamabuki ogon / showa, lotus, caustics, ripples, feeding |
| 1 | REALISTIC | Upstream aquarium: neon tetras, corydoras, plants, bubbles |
| 2 | FANTASY | Prism fish, ribbon eels, rose jellies |
| 3 | COMB JELLIES | Deep-sea ctenophores with rainbow comb rows |
| 4 | ABYSS | Anglerfish, hatchetfish, gulper eel, 450 plankton points |
| 5 | POKEMON | Projected-geometry pokémon |

Scene id equals the `TankTheme` enum; the choice is persisted in NVS.

## Performance

320×240, double-buffered, SPI at 40 MHz:

```
fps 17.1 | ms: sim 0.3  base 9.0  mid 0.0  glow 48.7  blm 0.0  front 0.0  post 0.0  in 2.0
KOI POND | landscape 320x240 | 3 creatures | worst 60.1 ms | heap 8058531
PONDPROF caus 12244 koi 30604 pads 6406 rip 1717 tot 50971 (us/frame)
```

This is a 16–19 fps pond, not 60 fps: the bottleneck is SPI + PSRAM bandwidth, not the CPU. Almost all of the frame cost is in `glow` — the alpha blending of koi and pads. `PONDPROF` prints a per-stage breakdown every 60 frames.

## How the koi are drawn

The part of this repo that cost the most blood (full parameter notes: [docs/KOI_ART.md](docs/KOI_ART.md)):

- **The body-width table must be Q8-scaled.** `koiProfile()` peaks at 1.02 behind the gill; storing `uint8(1.02 × 255)` wrapped to 4 and produced a 2-pixel water-coloured band behind the head every frame — the "detached head" bug. The table is now stored scaled by 200.
- **The tail fan follows a long baseline.** The fan angle is derived from `0.55 * atan((bend[24]-bend[16]) / (L*0.333))` instead of the last two tail points, so the whole fan does not snap sideways.
- **The tail fin is not painted white.** The fin membrane mixes 72 % toward warm white and the rays 16 %, fading along `rq = 0.22 + 0.78u`, with reduced alpha at the tip — white and slightly translucent only at the very end.
- **Inline or die.** `blendPx` and `hh` in `tank.h` must stay `static inline __attribute__((always_inline))`; otherwise the koi stage jumps from 18 ms to 28 ms.

### Feeding state machine

```
pellet → nearest koi becomes owner
owner: approach → slow at d<13 → open mouth at d<12 → suck at d<6 for 110 ms → swallow
                                  ↓
                    hard ripple 2.0 + mouth held open + hover 240–600 ms + burst forward
non-owner: swing in from the flank (±10 px tangential offset), 14 px lateral separation
loser: veers away at ±1.0, decaying smoothly over 0.64 s
```

## Repository layout

```
cyber-koi-pond/
├── main/
│   ├── main.cpp            # setup/loop, touch & button gestures, double-buffered flush
│   ├── tank.h              # upstream render pipeline + scene dispatch + perf-critical inlines
│   ├── pond.h              # ★ the whole koi pond implementation
│   ├── pond_types.h        # pond state (fish / pellets / ripples / pads)
│   ├── abyss.h, abyss_kernels.h, pokemon.h, pokemon_types.h, crab.h
│   ├── gfx_compat.h        # Arduino_GFX → esp_lcd shim
│   └── touch_ft6336.cpp/.h # FT6336G driver
├── docs/{BUILD,HARDWARE,KOI_ART}.md
├── images/
└── tools/
    ├── pond_scene_render.py   # offline renderer, 1:1 port of pond.h
    ├── pond_anim.py           # frame-by-frame driver → preview.gif
    └── koi_art_preview.py     # koi art preview, same parameters as firmware
```

## Known limitations

- 16–19 fps, not 60 fps — SPI and PSRAM bandwidth.
- The pond scene is landscape-only (`GT_LANDSCAPE 1`); portrait/rotation support from upstream was removed because it was never validated on this port.
- The voice/networking branch (`GLOW_XZ 1`) is kept in the tree but disabled by default; enabling it requires `esp_codec_dev` and `esp_audio_codec`.

## Credits & license

- Upstream: [Sparkadium/Digital-Aquarium](https://github.com/Sparkadium/Digital-Aquarium) (Glowtank, GPL-3.0). This repository is a derivative work and is released under **GPL-3.0** as well — see [LICENSE](LICENSE).
- Display / touch / audio init was written against LCDWIKI examples and Espressif's `esp_lcd` samples.

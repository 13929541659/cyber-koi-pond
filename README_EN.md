# Cyber Koi Pond

[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)](LICENSE)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-6.1-red.svg)](https://docs.espressif.com/projects/esp-idf/)
[![MCU](https://img.shields.io/badge/MCU-ESP32--S3-orange.svg)](https://www.espressif.com/en/products/socs/esp32-s3)
[![Release](https://img.shields.io/github/v/release/13929541659/cyber-koi-pond?color=brightgreen)](https://github.com/13929541659/cyber-koi-pond/releases)
[![Stars](https://img.shields.io/github/stars/13929541659/cyber-koi-pond?style=social)](https://github.com/13929541659/cyber-koi-pond/stargazers)

[中文](README.md) | **English**

### A koi pond on a 2.8" touch screen

Teal water, lotus pads and flowers, three koi drifting over the bottom. Tap the screen to scatter food — the fish converge from different directions, open their mouths, suck the pellets in, hover for a moment after swallowing. The one that loses the scramble flicks its tail away.

`ESP32-S3` · `2.8" 240×320 touch LCD` · `ESP-IDF 6.1` · `GPL-3.0` · offline, no cloud, collects nothing

![Top-down koi pond · animated preview](images/preview.gif)

<sub>Animated preview (480×360): `tools/pond_scene_render.py` is a 1:1 Python port of the firmware drawing code (`main/pond.h`), rendered frame by frame. Tail beats, mouth opening, caustic drift, ripples and pad sway all come from the same algorithm the board runs — not a screen recording.</sub>

**Just want to see it run?** Grab `koi-pond_v20.bin` from the [latest release](https://github.com/13929541659/cyber-koi-pond/releases) — merged single image, flash at `0x0`:

```bash
esptool --chip esp32s3 -p COM4 -b 460800 write-flash 0x0 koi-pond_v20.bin
```

---

## What this is

A fork-of-a-port: [Sparkadium/Digital-Aquarium](https://github.com/Sparkadium/Digital-Aquarium) (Glowtank, Waveshare ESP32-C6-LCD-1.47, Arduino) rebuilt on **ESP-IDF** and extended with a brand-new scene. The upstream procedural aquarium pipeline (fish AI, lighting, caustics, plants, deep-sea creatures, pokémon) is fully preserved; this port adds three things:

1. **A hand-written top-down koi pond scene (KOI POND), set as the default** — vector koi, lotus pads and flowers, ripples, and a feeding / contested-food state machine. No sprites, no textures: everything is drawn procedurally.
2. **Ported to the ES3C28P** — a small `esp_lcd` compatibility layer, FT6336G touch driver, landscape layout, double buffering with SPI DMA pushed from the second core.
3. **Touch interaction** — tap to feed, long-press for a sinking wafer, extra-long-press to switch scenes, double-tap to dim the backlight.

## On hardware

![A bowl of fish on the desk](images/in-use.jpg)

<sub>Desk shot: acrylic sandwich shell on brass standoffs, one Type-C cable. No water changes, no feeding, nothing dies. What you see on screen is computed live.</sub>

<p align="center">
<img src="images/board.png" width="48%" alt="ES3C28P board">
<img src="images/board-screen.png" width="48%" alt="screen 1:1">
</p>

<sub>Left: LCDWIKI ES3C28P (ESP32-S3 / 2.8" 240×320 IPS ILI9341V + FT6336G touch), landscape, double buffered with SPI DMA on the second core, ~18 fps. Right: screen crop at 1:1 (native 320×240 upscaled 4×) showing the actual pixel layout.</sub>

## Bill of materials

Nothing exotic — all common parts, no soldering (prices are typical China retail in late 2026, for reference only):

| Part | Notes | Price |
| --- | --- | --- |
| LCDWIKI ES3C28P | ESP32-S3 + 2.8" 240×320 IPS + capacitive touch + speaker + TF slot, USB-C on board | $10–13 |
| Acrylic sandwich shell | 3 mm laser-cut, or just use the shell that ships with the board | $2–4 |
| M3 standoffs + screws | 4 sets, to hold the two acrylic layers apart | <$1 |
| USB-C cable | power and flashing, one cable | <$1 |

Roughly **$15–20** in total. The board's stock acrylic shell works too, it just has less depth than a proper "bowl".

## Build & flash

```bash
# ESP-IDF 6.1, target esp32s3
idf.py set-target esp32s3
idf.py build
idf.py -p COM4 flash monitor
```

Defaults live in `sdkconfig.defaults` (16 MB flash, 8 MB octal PSRAM @80 MHz, CPU 240 MHz, 8 KB main task stack, `-O2` performance optimisation, FreeRTOS tick 1000 Hz, USB-Serial-JTAG console). `sdkconfig` is generated on first build — **do not commit it**.

Merged image (optional, handy for distribution):

```bash
esptool --chip esp32s3 merge-bin -o glowtank.bin \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/glowtank.bin
esptool --chip esp32s3 -p COM4 -b 460800 write-flash 0x0 glowtank.bin
```

More detail and the problems hit along the way: [docs/BUILD.md](docs/BUILD.md). Pins and wiring: [docs/HARDWARE.md](docs/HARDWARE.md).

## Controls

| Gesture | Action |
| --- | --- |
| Tap | Drop 5 pellets near the finger; koi rise to feed |
| Hold 0.55 s | Drop a sinking wafer |
| Hold 2 s, release | Switch to the next scene |
| Double tap | Toggle backlight (255 / 45) |
| BOOT button | Same as touch |

Taps are debounced by 380 ms, so a double tap never scatters food by accident.

## Scenes

| # | Theme | Content |
| --- | --- | --- |
| 0 | **KOI POND** (default) | Top-down ceramic bowl: kohaku / yamabuki ogon / showa, lotus, caustics, ripples, feeding |
| 1 | REALISTIC | Upstream aquarium: neon tetras, corydoras, plants, bubbles |
| 2 | FANTASY | Prism fish, ribbon eels, rose jellies |
| 3 | COMB JELLIES | Deep-sea ctenophores with rainbow comb rows |
| 4 | ABYSS | Anglerfish, hatchetfish, gulper eel, 450 plankton points |
| 5 | POKEMON | Projected-geometry pokémon |

Scene id equals the `TankTheme` enum; the choice is persisted in NVS (key `theme2`).

## Performance

320×240, double buffered, SPI at 40 MHz:

```
fps 17.1 | ms: sim 0.3  base 9.0  mid 0.0  glow 48.7  blm 0.0  front 0.0  post 0.0  in 2.0
KOI POND | landscape 320x240 | 3 creatures | worst 60.1 ms | heap 8058531
PONDPROF caus 12244 koi 30604 pads 6406 rip 1717 tot 50971 (us/frame)
```

- ~18.7 fps with 2 koi, ~16.5 fps with 3;
- nearly all of the frame cost is `glow` (alpha blending of koi and pads); caustics and the baked water base use lookup tables and caches;
- `PONDPROF` prints a per-stage breakdown every 60 frames — read it first before touching pond code.

## How the koi are drawn

The part of this repo that cost the most blood (full parameter notes: [docs/KOI_ART.md](docs/KOI_ART.md)).

![A single frame, up close](images/preview.png)

<sub>Same algorithm, single frame at 640×480 (2× supersampled) — for inspecting patch layout, pad notches and veins.</sub>

- **The body-width table must be Q8-scaled.** `koiProfile()` peaks at 1.02 behind the gill; storing `uint8(1.02 × 255)` wrapped to 4 and produced a 2-pixel water-coloured band behind the head every frame — the "detached head" bug. The table is now stored scaled by 200 (peak 204 still fits in a byte), read back as `hw = Wd * (...) / 200`.
- **The tail fan follows a long baseline.** The fan angle is derived from `0.55 * atan((bend[24]-bend[16]) / (L*0.333))` instead of the last two tail points, so the whole fan does not snap sideways. Both lobes lag the peduncle slightly in phase and amplitude — that is what makes the trail feel slow and heavy.
- **The tail fin is not painted white.** The root colour comes from the patch probability at the peduncle (`koiPatch[kind][31][8]`); the membrane mixes 72 % toward warm white and the rays 16 %, fading along `rq = 0.22 + 0.78u`, with reduced alpha at the tip — white and slightly translucent only at the very end.
- **Performance red line:** `blendPx` and `hh` in `tank.h` must stay `static inline __attribute__((always_inline))`. Change the code size and the compiler may stop inlining, and the koi stage jumps from 18 ms to 28 ms.
- **Shared memory:** all scenes share one `union CreatureStorage`; `PondState` must not exceed `CommunityState`, guarded by `static_assert`. Check the headroom before adding fields.

### Feeding state machine

```
each pellet → nearest koi becomes owner
owner: approach → slow at d<13 → open mouth at d<12 → suck at d<6 for 110 ms → swallow
                                  ↓
                hard ripple 2.0 + mouth held open + hover 240–600 ms + burst forward
non-owner: swing in from the flank (±10 px tangential offset), 14 px lateral separation
loser: veers away at ±1.0, decaying smoothly over 0.64 s
```

## FAQ

**Can it run at 60 fps?** No — 16–19 fps today, and the bottleneck is SPI + PSRAM bandwidth, not the CPU: every frame pushes 320×240×2 B to the panel. Options: lower resolution (160×120 leaves ~4× headroom), partial refresh, or a QSPI/RGB panel.

**Can I use a round display?** Yes, with a layout change. The pond is a top-down composition, so a circular bezel crops exactly the corners — arguably it looks *more* like a real bowl. Watch out: most round boards are QSPI or RGB, so the `gfx_compat.h` layer needs rewriting for the new panel. 240×240 round panels are the least work.

**Why not LVGL / TFT_eSPI?** Upstream computes every pixel itself (caustics, alpha blending, body gradients) straight into the framebuffer. Inserting a GUI framework in that path only costs speed; all this port needs from the platform is `esp_lcd` `draw_bitmap`.

**WiFi fish feeding / phone control?** The tree keeps `net_link.h`, `ws_link.h` and `voice_ui.h` behind `GLOW_XZ 1`, off by default. Enabling it requires adding `esp_codec_dev` and `esp_audio_codec` back to `REQUIRES` in `main/CMakeLists.txt`.

**Does it really not need feeding?** Really. The pellets are drawn too.

## Roadmap

- [x] ESP-IDF 6.1 port + touch interaction
- [x] Top-down koi pond scene (vector koi / lotus / caustics / feeding scramble)
- [x] Offline renderer + animated preview (same code path as firmware)
- [ ] Round-display version (240×240 / 412×412, matching 3D-printed bowl)
- [ ] Shell STL and printing notes
- [ ] Lower-bandwidth partial refresh

## Repository layout

```
cyber-koi-pond/
├── CMakeLists.txt
├── partitions.csv
├── sdkconfig.defaults
├── main/
│   ├── main.cpp            # setup/loop, touch & button gestures, double-buffered flush
│   ├── tank.h              # upstream render pipeline + scene dispatch + perf-critical inlines
│   ├── pond.h              # ★ the whole koi pond implementation
│   ├── pond_types.h        # pond state (fish / pellets / ripples / pads)
│   ├── abyss.h, abyss_kernels.h, pokemon.h, pokemon_types.h, crab.h
│   ├── tank_layout.h       # layout constants
│   ├── gfx_compat.h        # Arduino_GFX → esp_lcd shim
│   ├── arduino_compat.h    # thin millis/delay/pinMode/Preferences shims
│   ├── board_config.h      # ES3C28P pin map
│   ├── touch_ft6336.cpp/.h # FT6336G driver
│   └── cn_font.h           # CJK font (voice branch only, not compiled by default)
├── docs/{BUILD,HARDWARE,KOI_ART}.md
├── images/
└── tools/
    ├── pond_scene_render.py   # offline renderer, 1:1 port of pond.h
    ├── pond_anim.py           # frame-by-frame driver → preview.gif
    └── koi_art_preview.py     # koi art preview, same parameters as firmware
```

## Known limitations

- 16–19 fps, not 60 fps — SPI and PSRAM bandwidth.
- The pond scene is landscape-only (`GT_LANDSCAPE 1`); the upstream portrait/rotation path was never validated on this port and has been removed.
- The voice/networking branch (`GLOW_XZ 1`) is kept in the tree but disabled by default; enabling it requires `esp_codec_dev` and `esp_audio_codec`.

## Credits & license

- Upstream: [Sparkadium/Digital-Aquarium](https://github.com/Sparkadium/Digital-Aquarium) (Glowtank, GPL-3.0). This repository is a derivative work and is released under **GPL-3.0** as well — see [LICENSE](LICENSE).
- Real-world photos used for art reference during development are public material; none are redistributed here.
- Display / touch / audio init was written against LCDWIKI examples and Espressif's `esp_lcd` samples.

<br>

<sub>If this pond made you stop scrolling, a ⭐ is enough. Questions, other panels, shell dimensions — open an [Issue](https://github.com/13929541659/cyber-koi-pond/issues). Changelog: [CHANGELOG.md](CHANGELOG.md).</sub>

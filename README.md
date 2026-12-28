# PicoGPU Demo

A full-featured demo application for the **[PicoGPU](https://github.com/misaalanshori/PicoGPU)** graphics coprocessor, running on an **ESP32-S3** host connected to an **RP2350 PicoGPU** via SPI. The demo exercises every GPU feature through 18 animated scenes, with a live telemetry overlay and full serial debug output.

For a full LVGL desktop UI (which also includes all 18 scenes of this demo in its GPU Lab), see [PicoGPU_LVGL_Demo](https://github.com/misaalanshori/PicoGPU_LVGL_Demo).

---

## Hardware

| Component | Part |
|---|---|
| Host MCU | YD-ESP32-S3 (ESP32-S3-WROOM-1, 8 MB PSRAM, 16 MB Flash) |
| GPU | RP2350 PicoGPU |
| Framework | Arduino via PlatformIO |
| SPI clock | 20 MHz (responses are read at 8 MHz) |

### ESP32-S3 ↔ RP2350

| Signal | ESP32-S3 | RP2350 | Direction | Notes |
|---|---|---|---|---|
| MOSI  | GPIO11 | GP0 | Host → GPU | FSPI MOSI |
| SCK   | GPIO12 | GP2 | Host → GPU | FSPI CLK |
| MISO  | GPIO13 | GP3 | GPU → Host | FSPI MISO — query responses only |
| CS    | GPIO10 | GP1 | Host → GPU | FSPI CS0, software-controlled, active LOW |
| D/C   | GPIO9  | GP4 | Host → GPU | LOW = command byte, HIGH = payload |
| BUSY  | GPIO8  | GP5 | GPU → Host | HIGH = do not start a transaction |
| TE    | GPIO3  | GP6 | GPU → Host | HIGH for the whole VBLANK |
| RESET | GPIO4  | GP7 | Host → GPU | Active LOW; returns GPU to UNINITIALIZED |

> **Note:** GPIO35/36/37 are reserved for internal PSRAM/flash on the WROOM-1 module and must not be used.

---

## Building & Flashing

The complete instructions for both boards, and for running the demo on a PC without
any hardware, are in
[RUNNING.md of the PicoGPU repository](https://github.com/misaalanshori/PicoGPU/blob/main/RUNNING.md).

```powershell
pio device list                              # the ESP32-S3 is the port with VID:PID=303A
pio run                                      # compile
pio run -t upload --upload-port COM10        # flash; use your port
pio device monitor -p COM10 -b 115200        # log
```

- Give the port: with the GPU connected too, PlatformIO may pick the wrong board.
- Use the USB connector that goes straight to the ESP32. The one behind the USB-to-UART chip does not show the log.
- If the upload cannot connect, hold **BOOT**, press **RST** once, release **BOOT**, and try again.
- Flash the GPU with the firmware of the same version.

---

## Project Structure

```
PicoGPU_Demo/
├── src/
│   ├── main.cpp               # Scene carousel loop
│   ├── gpu_hal.h / .cpp       # ESP32-S3 SPI HAL (implements gpu_hal_* for SDK)
│   ├── demo_config.h          # Pin assignments, timing constants
│   ├── color_utils.h          # RGB332 / RGB565 helpers + curated palette
│   ├── asset_sprites.h        # Inline 8bpp sprite data (star, rocket, 9-patch, ball)
│   ├── asset_tiles.h          # Inline tileset + 20×15 tilemap data
│   ├── debug_overlay.h / .cpp # Live GPU telemetry bar + serial logging
│   └── scenes/
│       ├── scene_boot.*       # Scene  0 — boot sequence
│       ├── scene_profiles.*   # Scene  1 — profile parade
│       ├── scene_dither.*     # Scene  2 — dithering modes
│       ├── scene_blend.*      # Scene  3 — blend modes
│       ├── scene_primitives.* # Scene  4 — primitives gallery
│       ├── scene_fpu.*        # Scene  5 — FPU primitives
│       ├── scene_sprites.*    # Scene  6 — sprite engine
│       ├── scene_9patch.*     # Scene  7 — 9-patch panels + region capture
│       ├── scene_text.*       # Scene  8 — text rendering
│       ├── scene_scissor.*    # Scene  9 — scissor stack
│       ├── scene_chromakey.*  # Scene 10 — chroma key transparency
│       ├── scene_regions.*    # Scene 11 — region operations
│       ├── scene_tilemap.*    # Scene 12 — tile engine
│       ├── scene_named_vram.* # Scene 13 — named VRAM management
│       ├── scene_display_list.*# Scene 14 — display lists
│       ├── scene_errors.*     # Scene 15 — error injection & recovery
│       ├── scene_te_sync.*    # Scene 16 — single-buffer TE VBLANK sync
│       └── scene_script.*     # Scene 17 — a script draws on the GPU
└── lib/
    └── host_sdk/              # PicoGPU Host SDK (unmodified)
        ├── gpu_driver.h / .c
        ├── gpu_opcodes.h
        ├── gpu_profiles.h
        └── DOCS.md
```

---

## Scene Overview

Scenes advance automatically every 4–8 seconds. A status bar at the bottom of every frame shows live GPU telemetry.

| # | Scene | GPU Features Exercised |
|---|---|---|
| 0 | **Boot Sequence** | Hardware RESET, SOFT_RESET, GET_VERSION, GET_CAPABILITIES, GET_PROFILE, GET_VM_STATE, SYSTEM_CONFIG |
| 1 | **Profile Parade** | SYSTEM_CONFIG with all 6–8 profile IDs, SET_PIXEL_FORMAT (all bpp classes) |
| 2 | **Dither Showcase** | SET_DITHER_MODE: NONE, BAYER2, BAYER4 — side-by-side animated gradients |
| 3 | **Blend Modes** | SET_BLEND_MODE: OVERWRITE, XOR, OR, AND — four-quadrant overlapping circles |
| 4 | **Primitives Gallery** | All 16 DRAW_PRIMITIVE sub-opcodes: pixel, line, dashed line, rect, rect filled, rounded rect, circle, ellipse, arc, triangle, polygon, flood fill |
| 5 | **FPU Showcase** | BEZIER_QUAD, BEZIER_CUBIC, GRADIENT_RECT, TRIANGLE_GRADIENT (Gouraud) — graceful fallback if FPU unavailable |
| 6 | **Sprite Engine** | BLIT_SPRITE (RAW + RLE), UPLOAD_VRAM, DRAW_VRAM_SPRITE with all 7 transform flags, palette silhouette effect |
| 7 | **9-Patch & Capture** | DRAW_9PATCH at multiple sizes, CAPTURE_REGION_TO_VRAM + replay with transforms |
| 8 | **Text Rendering** | GET_FONT_METADATA, RENDER_TEXT at scales 1–4, centering, scissor-clipped text |
| 9 | **Scissor Stack** | PUSH_CLIP_RECT (nested 4-deep), POP_CLIP_RECT, deliberate overflow and underflow error tests |
| 10 | **Chroma Key** | SET_CHROMA_KEY, ENABLE_TRANSPARENCY — left/right split showing transparency on vs off |
| 11 | **Region Ops** | COPY_REGION, SCROLL_SCREEN (wrap + clamp), REPLACE_COLOR |
| 12 | **Tile Engine** | DRAW_TILEMAP — 8-tile sheet, 20×15 map, diagonal pixel-level scroll |
| 13 | **Named VRAM** | gpu_vram_alloc_named, gpu_vram_lookup, gpu_vram_free_named, error on bad lookup |
| 14 | **Display Lists** | BEGIN/END/EXEC_DISPLAY_LIST, 3-deep nested exec, double-BEGIN and BLIT-in-DL error tests |
| 15 | **Error Injection** | Deliberately triggers 9 distinct error codes and verifies GET_STATUS response and recovery |
| 16 | **TE VBLANK Sync** | Profile switch to single-buffer, TE pin interrupt, drawing within VBLANK window, SWAP_BUFFERS_IMMEDIATE |
| 17 | **Pawn Script** | A script on the GPU's second core draws every frame; the host sends one packet per second. LOAD/EXEC/SCHEDULE_PROCEDURE, SET_VM_MODE, a deliberately faulty procedure, VM_RESET |

---

## Debug Overlay

Every frame renders a status bar at the bottom of the screen:

```
F:1234 FPS:60 RNG:23% VRAM:200K/314K ERR:0
```

| Field | Source |
|---|---|
| `F:` | Frame count from GET_FRAME_STATS |
| `FPS:` | Derived from `render_ms` |
| `RNG:` | Ring buffer peak % from GET_FRAME_STATS |
| `VRAM:` | GET_VRAM_USED / (USED + FREE) |
| `ERR:` | Cumulative GPU error events from GET_EVENTS |

All telemetry is also printed to the serial monitor. GPU errors are named (e.g. `CRC_FAIL`, `CLIP_OVF`) for easy identification.

---

## Feature Coverage

| Category | Status |
|---|---|
| All 35 SDK API functions | ✅ Called at least once |
| All 9 defined error codes | ✅ Provoked in Scene 15 |
| All 8 GPU profiles | ✅ Initialised in Scene 1 |
| All 7 sprite transform flags | ✅ Exercised in Scene 6 |
| All 3 dither modes | ✅ Compared in Scene 2 |
| All 4 blend modes | ✅ Demonstrated in Scene 3 |
| Display list nesting depth | ✅ Depth 3 in Scene 14 |
| Named VRAM alloc/lookup/free | ✅ Scene 13 |
| TE VBLANK interrupt | ✅ Scene 16 |
| Pawn scripts: load, exec, VBLANK schedule, parallel mode, fault handling | ✅ Scene 17 |
| RLE sprite encoding | ✅ Both BLIT_SPRITE and UPLOAD_VRAM paths |

---

## Notes

- **SPI link test**: at power-up the demo sends about 700 test packets at clocks from 2 to 40 MHz, with retries off, and logs how many arrive intact (`[LINK]` lines, also shown on the boot screen). It takes 1-2 s. If the configured clocks have errors on your wiring, the demo uses the fastest clean ones instead. What the result means:
  - *write 20.0 MHz or more, no warning*: the wiring is fine.
  - *slower than configured*: edges arrive too slowly, usually long or heavily loaded wires.
  - *packets are lost at any clock*: ringing or noise. Slowing down does not help; follow the advice in the log.
  - It finds links that damage more than about 1 in 100 packets of 2 KB. Rarer errors can go unnoticed. It says nothing about HDMI.
- **SPI speed** is set to 20 MHz (`demo_config.h`). The GPU accepts up to 40 MHz (`SPI_MAX_HZ` in the firmware); whether your wires do is what the link test finds out. If it reports more than 20 MHz, you can raise `GPU_SPI_FREQ_HZ`; leave `GPU_SPI_READ_FREQ_HZ` at 8 MHz.
- **Firmware 1.1.0 or newer** is required: the response format changed, so flash the GPU and this demo together. Scene 17 needs 1.2.0.
- **Scene 17** is drawn by `src/scripts/show.p`, which runs on the GPU. After changing it, compile it again: `python ../PicoGPU/tools/pawnc.py src/scripts/show.p -H src/scripts/show.h`.
- **Profile 0x05 / 0x13** (640×360 double 8bpp, 640×360 single 16bpp) have very limited VRAM (~18 KB). Scene 1 accounts for this.
- **FPU primitives** (Bézier, gradient, Gouraud) are guarded by `GPU_CAP_FPU_PRIMITIVES`. Scene 5 displays a clear message if the firmware was built without this feature.
- **TE wiring** is required for Scene 16. If GPIO3 is not connected to GP6, the scene draws without sync after a 50 ms timeout and logs a warning.
- All assets (sprites, tiles, tilemap) are stored as `const` arrays in flash — no SD card or filesystem required.

---

## Related Repositories

| Repository | Description |
|---|---|
| [PicoGPU](https://github.com/misaalanshori/PicoGPU) | RP2350 GPU coprocessor firmware, host SDK, and PC timing simulator |
| [PicoGPU_LVGL_Driver](https://github.com/misaalanshori/PicoGPU_LVGL_Driver) | LVGL 9.5 display and draw driver backed by PicoGPU |
| [PicoGPU_LVGL_Demo](https://github.com/misaalanshori/PicoGPU_LVGL_Demo) | ESP32-S3 LVGL desktop with apps, HDMI sound, web remote, and all 18 scenes in GPU Lab |
| [pico_hdmi](https://github.com/misaalanshori/pico_hdmi) | RP2350 HSTX DVI/HDMI output library used by PicoGPU |

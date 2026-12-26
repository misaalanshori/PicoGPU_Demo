// main.cpp — PicoGPU Feature Coverage Demo
// ESP32-S3 host (YD-ESP32-S3 WROOM-1 R8N16) via SPI to RP2350 PicoGPU.
//
// Scene carousel covering every PicoGPU firmware feature.
// See implementation_plan.md for full feature coverage map.

#include <Arduino.h>
#include "demo_config.h"
#include "gpu_hal.h"
#include "debug_overlay.h"
#include "benchmark.h"

// All scene headers
#include "scenes/scene_boot.h"
#include "scenes/scene_profiles.h"
#include "scenes/scene_dither.h"
#include "scenes/scene_blend.h"
#include "scenes/scene_primitives.h"
#include "scenes/scene_fpu.h"
#include "scenes/scene_sprites.h"
#include "scenes/scene_9patch.h"
#include "scenes/scene_text.h"
#include "scenes/scene_scissor.h"
#include "scenes/scene_chromakey.h"
#include "scenes/scene_regions.h"
#include "scenes/scene_tilemap.h"
#include "scenes/scene_named_vram.h"
#include "scenes/scene_display_list.h"
#include "scenes/scene_errors.h"
#include "scenes/scene_te_sync.h"
#include "scenes/scene_script.h"

extern "C" {
#include "gpu_driver.h"
}

// =============================================================================
// Scene table
// =============================================================================
struct Scene {
    const char *name;
    uint32_t    duration_ms;
    void (*init)(void);
    void (*update)(void);
    void (*exit)(void);
    bool draws_itself;  // no frame from loop(): the GPU produces the picture
};

static const Scene k_scenes[DEMO_SCENE_COUNT] = {
    // Scene 0 — Boot: longer duration so splash is readable
    { "Boot Sequence",        SCENE_SHORT_DURATION_MS,
      scene_boot_init,        scene_boot_update,        scene_boot_exit        },
    // Scene 1 — Profile Parade: 4.5s per profile × up to 6 profiles = ~27s needed.
    // Each profile switch kills DVI briefly — monitor needs ~2s to resync before the
    // image appears, then ~2.5s of visible time. 30s gives full coverage + headroom.
    { "Profile Parade",       30000u,
      scene_profiles_init,    scene_profiles_update,    scene_profiles_exit    },
    // Scene 2 — Dithering
    { "Dither Showcase",      SCENE_DEFAULT_DURATION_MS,
      scene_dither_init,      scene_dither_update,      scene_dither_exit      },
    // Scene 3 — Blend Modes
    { "Blend Modes",          SCENE_DEFAULT_DURATION_MS,
      scene_blend_init,       scene_blend_update,       scene_blend_exit       },
    // Scene 4 — Primitives Gallery
    { "Primitives Gallery",   SCENE_LONG_DURATION_MS,
      scene_primitives_init,  scene_primitives_update,  scene_primitives_exit  },
    // Scene 5 — FPU Primitives
    { "FPU Showcase",         SCENE_DEFAULT_DURATION_MS,
      scene_fpu_init,         scene_fpu_update,         scene_fpu_exit         },
    // Scene 6 — Sprite Engine
    { "Sprite Engine",        SCENE_DEFAULT_DURATION_MS,
      scene_sprites_init,     scene_sprites_update,     scene_sprites_exit     },
    // Scene 7 — 9-Patch + Capture
    { "9-Patch & Capture",    SCENE_DEFAULT_DURATION_MS,
      scene_9patch_init,      scene_9patch_update,      scene_9patch_exit      },
    // Scene 8 — Text Rendering
    { "Text Rendering",       SCENE_DEFAULT_DURATION_MS,
      scene_text_init,        scene_text_update,        scene_text_exit        },
    // Scene 9 — Scissor Stack
    { "Scissor Stack",        SCENE_DEFAULT_DURATION_MS,
      scene_scissor_init,     scene_scissor_update,     scene_scissor_exit     },
    // Scene 10 — Chroma Key
    { "Chroma Key",           SCENE_DEFAULT_DURATION_MS,
      scene_chromakey_init,   scene_chromakey_update,   scene_chromakey_exit   },
    // Scene 11 — Region Ops
    { "Region Operations",    SCENE_LONG_DURATION_MS,
      scene_regions_init,     scene_regions_update,     scene_regions_exit     },
    // Scene 12 — Tile Engine
    { "Tile Engine",          SCENE_DEFAULT_DURATION_MS,
      scene_tilemap_init,     scene_tilemap_update,     scene_tilemap_exit     },
    // Scene 13 — Named VRAM
    { "Named VRAM",           SCENE_SHORT_DURATION_MS,
      scene_named_vram_init,  scene_named_vram_update,  scene_named_vram_exit  },
    // Scene 14 — Display Lists
    { "Display Lists",        SCENE_DEFAULT_DURATION_MS,
      scene_display_list_init,scene_display_list_update,scene_display_list_exit},
    // Scene 15 — Error Testing
    { "Error Injection",      SCENE_DEFAULT_DURATION_MS,
      scene_errors_init,      scene_errors_update,      scene_errors_exit      },
    // Scene 16 — TE Sync (single buffer)
    { "TE VBLANK Sync",       SCENE_DEFAULT_DURATION_MS,
      scene_te_sync_init,     scene_te_sync_update,     scene_te_sync_exit     },
    // Scene 17 — Pawn Script (second core of the GPU draws, host is idle)
    { "Pawn Script",          SCENE_LONG_DURATION_MS,
      scene_script_init,      scene_script_update,      scene_script_exit,     true },
};

// =============================================================================
// Runtime state
// =============================================================================
static uint8_t  g_scene_idx    = 0;
static uint32_t g_scene_start  = 0;
static bool     g_scene_active = false;

// =============================================================================
// Scene management helpers
// =============================================================================
static void enter_scene(uint8_t idx) {
    const Scene &s = k_scenes[idx];
    debug_log("--- Entering scene %u/%u: %s ---", idx, DEMO_SCENE_COUNT - 1, s.name);
    s.init();
    g_scene_start  = millis();
    g_scene_active = true;
}

static void exit_scene(uint8_t idx) {
    const Scene &s = k_scenes[idx];
    debug_log("--- Exiting scene %u: %s ---", idx, s.name);
    s.exit();
    g_scene_active = false;
}

static void advance_scene(void) {
    exit_scene(g_scene_idx);
    g_scene_idx = (g_scene_idx + 1) % DEMO_SCENE_COUNT;

    // Scene 16 (TE sync) switches to single-buffer profile internally.
    // After it exits, it restores the standard profile.
    // All other scenes assume the standard 320×240 double-buffer profile.

    enter_scene(g_scene_idx);
}

// =============================================================================
// setup()
// =============================================================================
void setup(void) {
    Serial.begin(DEMO_SERIAL_BAUD);
    delay(300);  // let USB CDC settle

    debug_log("================================================");
    debug_log("PicoGPU Feature Coverage Demo");
    debug_log("Host: ESP32-S3 (YD-ESP32-S3 WROOM-1 R8N16)");
    debug_log("GPU:  RP2350 PicoGPU via SPI @ %d MHz", GPU_SPI_FREQ_HZ / 1000000);
    debug_log("================================================");

    // Initialise SPI HAL (configures all GPIO + SPI peripheral)
    gpu_hal_init();
    debug_log("HAL initialised.");

    // The boot scene handles RESET and GPU initialisation
    debug_overlay_init();

#ifdef DEMO_BENCHMARK
    benchmark_run();
#endif

    // Enter scene 0
    enter_scene(0);
}

// =============================================================================
// loop()
// =============================================================================
void loop(void) {
    if (g_scene_active && k_scenes[g_scene_idx].draws_itself) {
        k_scenes[g_scene_idx].update();
        if (millis() - g_scene_start >= k_scenes[g_scene_idx].duration_ms) advance_scene();
        return;
    }

    // --- Frame start ---
    gpu_begin_frame();
    debug_overlay_begin_frame(g_scene_idx, DEMO_SCENE_COUNT);

    // --- Update active scene ---
    if (g_scene_active) {
        k_scenes[g_scene_idx].update();
    }

    // --- Draw debug status bar (on top of scene content) ---
    debug_overlay_draw();

    // --- Frame end (triggers SWAP_BUFFERS in double-buffer mode) ---
    gpu_end_frame();

    // --- Advance scene after timeout ---
    if (millis() - g_scene_start >= k_scenes[g_scene_idx].duration_ms) {
        advance_scene();
    }
}
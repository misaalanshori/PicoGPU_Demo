// scene_te_sync.cpp — Scene 16: Single-Buffer Mode with TE (VBLANK) Synchronization.
// Tests: profile switch to single-buffer, TE pin interrupt, SWAP_BUFFERS_IMMEDIATE.
// Draws only during VBLANK window for tear-free single-buffer output.

#include "scene_te_sync.h"
#include "../demo_config.h"
#include "../color_utils.h"
#include "../debug_overlay.h"
#include "../gpu_hal.h"
#include <Arduino.h>
#include <stdio.h>

extern "C" {
#include "gpu_driver.h"
}

static volatile bool  g_in_vblank     = false;
static volatile uint32_t g_vblank_count = 0;
static volatile uint32_t g_vblank_ts  = 0;
static float          g_anim_t        = 0;

// TE interrupt handler — called at VBLANK RISING edge
static void IRAM_ATTR te_isr(void) {
    g_in_vblank  = true;
    g_vblank_ts  = (uint32_t)micros();
    g_vblank_count++;
}

void scene_te_sync_init(void) {
    debug_log("=== SCENE 16: TE SYNC (SINGLE BUFFER) ===");
    g_vblank_count = 0;
    g_in_vblank    = false;
    g_anim_t       = 0;

    // Switch to single-buffer profile for this scene
    debug_log("Switching to GPU_PROFILE_640x480_SINGLE for TE demo...");
    gpu_system_config(GPU_PROFILE_640x480_SINGLE, GPU_RESERVE_VM_NO);
    gpu_wait_not_busy(5000);
    gpu_set_pixel_format(GPU_PIXEL_FORMAT_RGB332);
    gpu_enable_frame_stats(true);
    debug_overlay_set_display(640, 480, false);
    debug_log("Single-buffer profile active.");

    // Attach TE interrupt
    gpu_hal_attach_te_interrupt(te_isr);
    debug_log("TE interrupt attached on GPIO%d.", GPU_PIN_TE);
}

void scene_te_sync_update(void) {
    // Wait for TE RISING (VBLANK start) — spin wait with timeout
    uint32_t wait_start = millis();
    while (!g_in_vblank) {
        if (millis() - wait_start > 50) {
            // TE not firing — draw anyway (TE may not be wired)
            debug_log("TE timeout — drawing without sync");
            break;
        }
        delayMicroseconds(10);
    }
    g_in_vblank = false;  // consumed

    // ---- All drawing within VBLANK window (~1.4ms for 640x480@60) ----
    g_anim_t += 0.016f;
    float ang = g_anim_t;

    // Use 640x480 space for single-buffer profile
    const int16_t W = 640, H = 480;

    gpu_fill_screen(rgb332(5, 5, 20));

    // Title
    gpu_render_text(4, 4, 0, COL_CYAN, 1, "TE Sync: Single-Buffer VBLANK Drawing");
    char buf[64];
    snprintf(buf, sizeof(buf), "VBLANK count: %lu  Profile: 0x02 (640x480 SGL)",
             (unsigned long)g_vblank_count);
    gpu_render_text(4, 14, 0, COL_GRAY_LIGHT, 1, buf);

    // Animated spirograph-like pattern
    for (int i = 0; i < 20; i++) {
        float a = ang + (float)i * 0.314f;
        float b = ang * 0.7f + (float)i * 0.5f;
        int16_t x0 = W/2 + (int16_t)(cosf(a) * 120 + cosf(b) * 60);
        int16_t y0 = H/2 + (int16_t)(sinf(a) * 80  + sinf(b) * 40);
        int16_t x1 = W/2 + (int16_t)(cosf(a + 0.3f) * 120 + cosf(b + 0.3f) * 60);
        int16_t y1 = H/2 + (int16_t)(sinf(a + 0.3f) * 80  + sinf(b + 0.3f) * 40);
        uint8_t col = rgb332((uint8_t)(sinf(a)*127+128),
                             (uint8_t)(sinf(b)*127+128),
                             (uint8_t)(cosf(a+b)*127+128));
        gpu_line(x0, y0, x1, y1, 2, col);
    }

    // Pulsing center circle
    int16_t cr = (int16_t)(30 + sinf(ang * 3) * 20);
    gpu_circle_filled(W/2, H/2, cr, rgb332(200, 100, 50));
    gpu_circle(W/2, H/2, cr + 8, 3, COL_WHITE);

    // TE timing info
    snprintf(buf, sizeof(buf), "Last TE: %lu us ago",
             (unsigned long)((uint32_t)micros() - g_vblank_ts));
    gpu_render_text(4, H - 20, 0, COL_YELLOW, 1, buf);

    // In single-buffer mode, we use SWAP_BUFFERS_IMMEDIATE since we're
    // already inside the VBLANK window
    gpu_swap_buffers_immediate();
}

void scene_te_sync_exit(void) {
    // Detach TE interrupt
    gpu_hal_detach_te_interrupt();
    debug_log("TE interrupt detached.");

    // Restore standard profile
    debug_log("Restoring standard profile 0x01...");
    gpu_system_config(GPU_PROFILE_320x240_DOUBLE, GPU_RESERVE_VM_NO);
    gpu_wait_not_busy(5000);
    gpu_set_pixel_format(GPU_PIXEL_FORMAT_RGB332);
    gpu_set_dither_mode(0x02);
    gpu_enable_frame_stats(true);
    debug_overlay_set_display(DISP_W, DISP_H, false);
    debug_log("Standard profile restored after TE scene.");
}

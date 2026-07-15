// scene_dither.cpp — Scene 2: Dithering showcase.
// Tests: SET_DITHER_MODE (NONE=0, BAYER2=1, BAYER4=2)
// Shows three side-by-side vertical gradient strips with different dither modes.

#include "scene_dither.h"
#include "../demo_config.h"
#include "../color_utils.h"
#include "../debug_overlay.h"
#include <Arduino.h>

extern "C" {
#include "gpu_driver.h"
}

static bool g_drawn = false;
static uint32_t g_tick = 0;

void scene_dither_init(void) {
    debug_log("=== SCENE 2: DITHER SHOWCASE ===");
    g_drawn = false;
    g_tick  = 0;
}

static void draw_gradient_column(int16_t x, int16_t w, uint8_t dither_mode,
                                  uint8_t r0, uint8_t g0, uint8_t b0,
                                  uint8_t r1, uint8_t g1, uint8_t b1) {
    gpu_set_dither_mode(dither_mode);
    int16_t draw_h = DISP_DRAW_H - 30; // leave room for labels
    for (int16_t py = 0; py < draw_h; py++) {
        float t = (float)py / (float)(draw_h - 1);
        uint8_t r = lerp_u8(r0, r1, t);
        uint8_t g = lerp_u8(g0, g1, t);
        uint8_t b = lerp_u8(b0, b1, t);
        uint8_t col = rgb332(r, g, b);
        gpu_rect_filled(x, 26 + py, w, 1, col);
    }
    gpu_set_dither_mode(0x00); // restore
}

void scene_dither_update(void) {
    g_tick++;
    if (!g_drawn || g_tick == 1) {
        // Cycle gradient hue slowly based on tick
        uint8_t hshift = (uint8_t)(millis() / 40);

        gpu_fill_screen(COL_BLACK);

        // Title
        gpu_render_text(4, 4, 0, COL_WHITE, 1, "Dithering: NONE vs BAYER2 vs BAYER4");

        int16_t col_w = (DISP_W - 6) / 3;

        // Column 1 — NONE
        draw_gradient_column(2, col_w, 0x00,
                             (uint8_t)(hshift), 0, 0,
                             255, (uint8_t)(hshift), 0);
        gpu_render_text(2, DISP_DRAW_H - 20, 0, COL_WHITE, 1, "NONE");

        // Column 2 — BAYER2
        draw_gradient_column(2 + col_w + 1, col_w, 0x01,
                             0, (uint8_t)(hshift), 0,
                             0, 255, (uint8_t)(hshift));
        gpu_render_text(2 + col_w + 1, DISP_DRAW_H - 20, 0, COL_WHITE, 1, "BAYER2");

        // Column 3 — BAYER4
        draw_gradient_column(2 + (col_w + 1)*2, col_w, 0x02,
                             0, 0, (uint8_t)(hshift),
                             (uint8_t)(hshift), 0, 255);
        gpu_render_text(2 + (col_w + 1)*2, DISP_DRAW_H - 20, 0, COL_WHITE, 1, "BAYER4");

        // Dividers
        gpu_line(2 + col_w, 20, 2 + col_w, DISP_DRAW_H - 24, 1, COL_GRAY_MID);
        gpu_line(2 + (col_w+1)*2, 20, 2 + (col_w+1)*2, DISP_DRAW_H - 24, 1, COL_GRAY_MID);

        g_drawn = true;
    }
}

void scene_dither_exit(void) {
    // Restore Bayer4 for subsequent scenes
    gpu_set_dither_mode(0x02);
}

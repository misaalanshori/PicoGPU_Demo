// benchmark.cpp — how long commands take, from the first SPI clock until drawn.
// BUSY only says that the GPU can take the next packet. A query is answered
// after everything sent before it, so each command is followed by GET_STATUS;
// the time of a GET_STATUS alone is subtracted.

#include "benchmark.h"
#include "demo_config.h"
#include "color_utils.h"
#include "debug_overlay.h"
#include "gpu_hal.h"
#include <Arduino.h>
#include <string.h>

extern "C" {
#include "gpu_driver.h"
}

// Other ones: build_flags = -DBENCHMARK_PROFILES=0x24,0x53
// Only tests with this in their name: -DBENCHMARK_ONLY=\"sprite\"
#ifndef BENCHMARK_PROFILES
#define BENCHMARK_PROFILES GPU_PROFILE_320x240_DOUBLE, GPU_PROFILE_640x480_SINGLE, GPU_PROFILE_320x180_16BPP, GPU_PROFILE_640x480_4BPP
#endif

static int16_t  W, H;
static uint16_t A, B;  // two colours of the active format

struct Test {
    const char *name;
    void (*draw)(void);
};

// Pictures in VRAM for the tests that draw some
enum {
    IMAGE   = 0,              // 64x64 RGB565, and a mask of 64x64 A8 right behind it
    MASK    = IMAGE + 8192,
    LETTER  = MASK + 4096,    // 10x14 A4
    TILES   = LETTER + 256,   // 16x16, four of them with 8 bits per pixel
    MAP     = TILES + 2048,   // 40x30
    SURFACE = MAP + 1200,     // 100x80 RGB565
    PICTURES = SURFACE + 16000,
};
static uint8_t s_batch[GPU_BATCH_MAX];

// The letter o, 10x14, with smooth edges
static const uint8_t k_letter[70] = {
    0x00, 0x00, 0x00, 0x00, 0x00,  0x00, 0x00, 0x00, 0x00, 0x00,  0x00, 0x00, 0x00, 0x00, 0x00,  0x00, 0x4B, 0xEE, 0xB4, 0x00,
    0x05, 0xFF, 0xCC, 0xFF, 0x50,  0x0D, 0xF6, 0x00, 0x6F, 0xD0,  0x3F, 0xF0, 0x00, 0x0F, 0xF3,  0x4F, 0xE0, 0x00, 0x0E, 0xF4,
    0x4F, 0xE0, 0x00, 0x0E, 0xF4,  0x3F, 0xF0, 0x00, 0x0F, 0xF3,  0x0D, 0xF6, 0x00, 0x6F, 0xD0,  0x05, 0xFF, 0xCC, 0xFF, 0x50,
    0x00, 0x4B, 0xEE, 0xB4, 0x00,  0x00, 0x00, 0x00, 0x00, 0x00,
};

static void picture(int16_t w, int16_t h, uint8_t format, uint8_t opacity, uint8_t flags) {
    const bool mask = format == GPU_IMAGE_A8;
    const gpu_image_t image = { 5, 6, (uint16_t)w, (uint16_t)h, mask ? MASK : IMAGE, 64, 64, 0, format, flags, opacity, A, nullptr };
    gpu_draw_image(&image);
}

static void turned(void) {
    static const gpu_transform_t turn = { 0, 32 << 16, 46341, -46341, 46341, 46341 };
    const gpu_image_t image = { 5, 6, 90, 90, IMAGE, 64, 64, 0, GPU_IMAGE_RGB565, GPU_IMAGE_SMOOTH, 255, 0, &turn };
    gpu_draw_image(&image);
}

static void letters(void) {
    gpu_glyph_t g[30];
    for (int i = 0; i < 30; i++) g[i] = { (int16_t)(4 + i * 10), 20, 10, 14, LETTER };
    gpu_draw_glyphs(A, 255, GPU_IMAGE_A4, g, 30);
}

static void together(void (*draw)(void)) {
    gpu_batch_begin(s_batch, sizeof(s_batch), nullptr);
    draw();
    gpu_batch_end();
}

// What an interface sends: many small commands of different kinds
static void interface(void) {
    for (int16_t i = 0; i < 12; i++) {
        const int16_t x = (int16_t)(4 + i % 4 * 70), y = (int16_t)(4 + i / 4 * 50);
        gpu_push_clip_rect(x, y, 64, 44);
        gpu_rect_rounded_filled(x, y, 64, 44, 6, B);
        gpu_line(x, (int16_t)(y + 12), (int16_t)(x + 63), (int16_t)(y + 12), 1, A);
        gpu_render_text((int16_t)(x + 4), (int16_t)(y + 2), 0, A, 1, "Button");
        gpu_circle_filled((int16_t)(x + 50), (int16_t)(y + 28), 9, A);
        gpu_blend_rect((int16_t)(x + 6), (int16_t)(y + 18), 30, 20, A, 100);
        gpu_pop_clip_rect();
    }
}

static const Test k_tests[] = {
    { "nothing",            [] { } },
    { "one pixel",          [] { gpu_set_pixel(1, 1, A); } },
    { "fill screen",        [] { gpu_fill_screen(A); } },
    { "filled rect",        [] { gpu_rect_filled(0, 0, W, H, B); } },
    { "same with XOR",      [] { gpu_set_blend_mode(1); gpu_rect_filled(0, 0, W, H, B); gpu_set_blend_mode(0); } },
    { "filled circle",      [] { gpu_circle_filled(W / 2, H / 2, 80, A); } },
    { "diagonal line",      [] { gpu_line(0, 0, W - 1, H - 1, 1, B); } },
    { "text, 30 letters",   [] { gpu_render_text(2, 2, 0, A, 1, "The quick brown fox jumps over"); } },
    { "gradient down",      [] { gpu_gradient_rect(0, 0, W, H, A, B, GPU_GRADIENT_VERTICAL); } },
    { "gradient across",    [] { gpu_gradient_rect(0, 0, W, H, A, B, GPU_GRADIENT_HORIZONTAL); } },
    { "gradient triangle",  [] { gpu_triangle_gradient(0, 0, A, 100, 0, B, 0, 100, A); } },
    { "bezier, 24 steps",   [] { gpu_bezier_quad(0, 0, W / 2, H - 1, W - 1, 0, 24, A); } },
    { "sprite 64x64",       [] { gpu_draw_vram_sprite(10, 10, 64, 64, 0, GPU_TRANSFORM_ROT_0, 0); } },
    { "scroll",             [] { gpu_scroll_screen(3, 5, GPU_SCROLL_CLAMP, A); } },
    { "scroll with wrap",   [] { gpu_scroll_screen(3, 5, GPU_SCROLL_WRAP, 0); } },
    { "replace color",      [] { gpu_replace_color(A, B); } },
    { "copy with wrap",     [] { gpu_copy_region(0, 0, 200, 150, -50, 100, GPU_REGION_FLAGS_WRAP); } },
    { "tile map",           [] { gpu_draw_tilemap(0, 4096, 16, 16, 40, 30, 3, 5); } },  // empty VRAM: all tiles black
    { "circle, border 6",   [] { gpu_circle(W / 2, H / 2, 80, 6, A); } },
    { "arc, border 6",      [] { gpu_arc(W / 2, H / 2, 80, 20, 300, 6, B); } },
};

// They came later. Changes to the tests above would make old results useless.
static const Test k_more[] = {
    { "nothing",            [] { } },
    { "500 pixels at once", [] { together([] { for (int16_t i = 0; i < 500; i++) gpu_set_pixel(i % 300, i / 4, A); }); } },
    { "interface at once",  [] { together(interface); } },
    { "30 letters, A4",     letters },
    { "upload 16 KB",       [] { for (uint32_t i = 0; i < 4; i++) gpu_upload_vram(PICTURES + i * 4000, 0, s_batch, 4000); } },
    { "picture 64x64",      [] { picture(64, 64, GPU_IMAGE_RGB565, 255, 0); } },
    { "same, half clear",   [] { picture(64, 64, GPU_IMAGE_RGB565, 128, 0); } },
    { "same, dithered",     [] { gpu_set_dither_mode(2); picture(64, 64, GPU_IMAGE_RGB565, 255, 0); gpu_set_dither_mode(0); } },
    { "mask 64x64",         [] { picture(64, 64, GPU_IMAGE_A8, 255, 0); } },
    { "scaled to 150x150",  [] { picture(150, 150, GPU_IMAGE_RGB565, 255, 0); } },
    { "same, smooth",       [] { picture(150, 150, GPU_IMAGE_RGB565, 255, GPU_IMAGE_SMOOTH); } },
    { "turned, smooth",     turned },
    // What an app does with a small picture of its own: the whole screen from 64x48 of it
    { "enlarged, smooth",   [] { const gpu_image_t image = { 0, 0, (uint16_t)W, (uint16_t)H, IMAGE, 64, 48, 0, GPU_IMAGE_RGB565, GPU_IMAGE_SMOOTH, 255, 0, nullptr }; gpu_draw_image(&image); } },
    // and LVGL with each area: into VRAM, and from there to the screen
    { "area, dithered",     [] {
        gpu_set_render_target(SURFACE, 320, 25, GPU_PIXEL_FORMAT_RGB565);
        const gpu_image_t image = { 0, 0, 320, 25, IMAGE, 64, 6, 0, GPU_IMAGE_RGB565, GPU_IMAGE_SMOOTH, 255, 0, nullptr };
        gpu_draw_image(&image);
        gpu_set_render_target_screen();
        gpu_set_dither_mode(2);
        const gpu_image_t area = { 0, 20, 320, 25, SURFACE, 320, 25, 0, GPU_IMAGE_RGB565, 0, 255, 0, nullptr };
        gpu_draw_image(&area);
        gpu_set_dither_mode(0);
    } },
    { "half clear 200x150", [] { gpu_blend_rect(10, 10, 200, 150, A, 128); } },
    { "sprite, mirrored",   [] { gpu_draw_vram_sprite(10, 10, 64, 64, 0, GPU_TRANSFORM_HFLIP, 0); } },
    { "sprite, turned",     [] { gpu_draw_vram_sprite(10, 10, 64, 64, 0, GPU_TRANSFORM_ROT_90, 0); } },
    { "sprite with a key",  [] { gpu_set_chroma_key(B); gpu_enable_transparency(true); gpu_draw_vram_sprite(10, 10, 64, 64, 0, 0, 0); gpu_enable_transparency(false); } },
    { "sprite with XOR",    [] { gpu_set_blend_mode(1); gpu_draw_vram_sprite(10, 10, 64, 64, 0, 0, 0); gpu_set_blend_mode(0); } },
    { "off-screen and back", [] {
        gpu_set_render_target(SURFACE, 100, 80, GPU_PIXEL_FORMAT_RGB565);
        gpu_rect_filled(0, 0, 100, 80, 0x1234);
        gpu_set_render_target_screen();
        const gpu_image_t image = { 20, 20, 100, 80, SURFACE, 100, 80, 0, GPU_IMAGE_RGB565, 0, 255, 0, nullptr };
        gpu_draw_image(&image);
    } },
    { "rounded rect",       [] { gpu_rect_rounded_filled(10, 10, 200, 120, 16, A); } },
    { "triangle",           [] { gpu_triangle_filled(10, 10, 200, 40, 60, 160, B); } },
    { "flood fill",         [] { gpu_rect_filled(0, 0, 200, 150, 0); gpu_circle(100, 75, 60, 3, B); gpu_flood_fill(1, 1, A); gpu_flood_fill(100, 75, B); } },
};

// Four times the same tile: a map of them is nothing special for the GPU
static void upload_pictures(void) {
    for (uint32_t at = 0; at < PICTURES; at += sizeof(s_batch) / 2) {
        for (uint32_t i = 0; i < sizeof(s_batch) / 2; i++) {
            const uint32_t k = at + i;
            s_batch[i] = k < MASK || k >= SURFACE ? (uint8_t)(k * 7 ^ k >> 6) : k < LETTER ? (uint8_t)(k & 1 ? k >> 2 : 255 * (k >> 5 & 1)) : k < MAP ? (uint8_t)(k * 13) : (uint8_t)(k & 3);
        }
        const uint32_t left = PICTURES - at;
        gpu_upload_vram(at, 0, s_batch, left < sizeof(s_batch) / 2 ? left : sizeof(s_batch) / 2);
    }
    gpu_upload_vram(LETTER, 0, k_letter, sizeof(k_letter));
}

// Send GET_STATUS and return when the GPU answers. The driver's own wait looks
// at BUSY only every 50 us after a while.
static uint32_t answered(void) {
    gpu_send_command(GPU_OP_GET_STATUS, NULL, 0);
    while (gpu_hal_busy()) { }
    const uint32_t t = micros();
    uint8_t response[5];
    gpu_hal_cs_assert();
    gpu_hal_spi_read(response, sizeof(response));
    gpu_hal_cs_deassert();
    return t;
}

static void run_tests(uint8_t id, const Test *tests, size_t count) {
    uint32_t query = 0;
    for (size_t k = 0; k < count; k++) {
        const Test &t = tests[k];
#ifdef BENCHMARK_ONLY
        if (k > 0 && !strstr(t.name, BENCHMARK_ONLY)) continue;
#endif
        const int n = 15;
        uint32_t us[n];
        for (int i = 0; i < n; i++) {
            // At another moment of the display's frame each time
            delayMicroseconds(300 + (i * 1117) % 2000);
            const uint32_t t0 = micros();
            t.draw();
            const uint32_t d = answered() - t0;
            int at = i;
            for (; at > 0 && us[at - 1] > d; at--) us[at] = us[at - 1];
            us[at] = d;
        }
        if (k == 0) query = us[n / 2];
        debug_log("[BENCH] 0x%02X %-18s %6ld us (%ld to %ld)", id, t.name,
                  (long)(us[n / 2] - query), (long)(us[0] - query), (long)(us[n - 1] - query));
    }
}

static void run_profile(uint8_t id) {
    gpu_profile_info_t p;
    gpu_profile_info(id, &p);
    gpu_system_config(id, GPU_RESERVE_VM_NO);
    W = (int16_t)p.width;
    H = (int16_t)p.height;
    switch (id >> 4) {
        case 0:  A = rgb332(255, 200, 0); B = rgb332(0, 0, 120); break;
        case 1:  A = rgb565(255, 200, 0); B = rgb565(0, 0, 120); break;
        default: A = 1; B = 2; break;  // from the palette
    }
    gpu_wait_not_busy(100);
    delay(5);
    run_tests(id, k_tests, sizeof(k_tests) / sizeof(*k_tests));
    if (gpu_get_vram_free() > PICTURES + 16000) {
        upload_pictures();
        run_tests(id, k_more, sizeof(k_more) / sizeof(*k_more));
    }
}

// What the ESP32 itself needs, in ns per call. CS stays high and a RESET follows,
// so the GPU does not mind.
static void time_host(const char *name, void (*call)(void)) {
    const int n = 1000;
    const uint32_t t0 = micros();
    for (int i = 0; i < n; i++) call();
    debug_log("[HOST] %-18s %6lu ns", name, (unsigned long)(micros() - t0));
}

static uint8_t s_bytes[128];

static void run_host(void) {
    time_host("nothing",         [] { });
    time_host("read a pin",      [] { gpu_hal_busy(); });
    time_host("write a pin",     [] { digitalWrite(GPU_PIN_DC, HIGH); });
    time_host("delay 2 us",      [] { gpu_hal_delay_us(2); });
    time_host("write 1 byte",    [] { gpu_hal_spi_write(s_bytes, 1); });
    time_host("write 13 bytes",  [] { gpu_hal_spi_write(s_bytes, 13); });
    time_host("write 64 bytes",  [] { gpu_hal_spi_write(s_bytes, 64); });
    time_host("write 128 bytes", [] { gpu_hal_spi_write(s_bytes, 128); });
    time_host("read 1 byte",     [] { gpu_hal_spi_read(s_bytes, 1); });
    time_host("read 5 bytes",    [] { gpu_hal_spi_read(s_bytes, 5); });
    time_host("write 1, read 1", [] { gpu_hal_spi_write(s_bytes, 1); gpu_hal_spi_read(s_bytes, 1); });
}

void benchmark_run(void) {
    run_host();
    gpu_hal_hardware_reset();
    gpu_wait_ready(5000);
    static const uint8_t profiles[] = { BENCHMARK_PROFILES };
    for (const uint8_t id : profiles) run_profile(id);
    debug_log("[BENCH] status 0x%02X, done", gpu_get_status());
}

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

extern "C" {
#include "gpu_driver.h"
}

static int16_t  W, H;
static uint16_t A, B;  // two colours of the active format

struct Test {
    const char *name;
    void (*draw)(void);
};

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

static void run_profile(uint8_t id, int16_t w, int16_t h) {
    gpu_system_config(id, GPU_RESERVE_VM_NO);
    W = w;
    H = h;
    const bool deep = (id & 0xF0) == 0x10;
    A = deep ? rgb565(255, 200, 0) : rgb332(255, 200, 0);
    B = deep ? rgb565(0, 0, 120) : rgb332(0, 0, 120);
    gpu_wait_not_busy(100);
    delay(5);
    uint32_t query = 0;
    for (const Test &t : k_tests) {
        const int n = 15;
        uint32_t us[n];
        for (int i = 0; i < n; i++) {
            // At another moment of the display's frame each time
            delayMicroseconds(300 + (i * 1117) % 2000);
            const uint32_t t0 = micros();
            t.draw();
            const uint32_t d = answered() - t0;
            int k = i;
            for (; k > 0 && us[k - 1] > d; k--) us[k] = us[k - 1];
            us[k] = d;
        }
        if (&t == k_tests) query = us[n / 2];
        debug_log("[BENCH] 0x%02X %-18s %6ld us (%ld to %ld)", id, t.name,
                  (long)(us[n / 2] - query), (long)(us[0] - query), (long)(us[n - 1] - query));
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
    run_profile(GPU_PROFILE_320x240_DOUBLE, 320, 240);
    run_profile(GPU_PROFILE_640x480_SINGLE, 640, 480);
    run_profile(GPU_PROFILE_320x180_16BPP, 320, 180);
    debug_log("[BENCH] status 0x%02X, done", gpu_get_status());
}

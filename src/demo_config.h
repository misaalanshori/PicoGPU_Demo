#pragma once
// demo_config.h — Hardware pin assignments and global timing constants
// ESP32-S3 (YD-ESP32-S3) → PicoGPU (RP2350) via SPI

#include <stdint.h>

// =============================================================================
// SPI / GPU Pin Assignments
// =============================================================================
// Using FSPI peripheral on ESP32-S3 (GPIO 9–13 range, freely assignable)
#define GPU_PIN_MOSI    11   // FSPI MOSI → GPU GP0 (SPI data in)
#define GPU_PIN_SCK     12   // FSPI CLK  → GPU GP2 (SPI clock)
#define GPU_PIN_MISO    13   // FSPI MISO ← GPU GP3 (query responses)
#define GPU_PIN_CS      10   // FSPI CS0  → GPU GP1 (chip select, active LOW)
#define GPU_PIN_DC       9   // GPIO      → GPU GP4 (D/C framing)
#define GPU_PIN_BUSY     8   // GPIO      ← GPU GP5 (busy, HIGH = not ready)
#define GPU_PIN_TE       3   // GPIO      ← GPU GP6 (tearing effect / VBLANK)
#define GPU_PIN_RESET    4   // GPIO      → GPU GP7 (active-LOW hardware reset)

// =============================================================================
// SPI Configuration
// =============================================================================
#define GPU_SPI_FREQ_HZ  20000000   // 20 MHz for commands and pixel data
// Responses are a few bytes, so read them slower: at 20 MHz the bit has to
// travel GPU -> wire -> ESP32 within 25 ns, at 8 MHz it has 62 ns.
#define GPU_SPI_READ_FREQ_HZ  8000000
#define GPU_SPI_MODE     SPI_MODE0  // CPOL=0, CPHA=0, MSB first

// =============================================================================
// Demo Timing
// =============================================================================
#define SCENE_DEFAULT_DURATION_MS  6000   // default hold time per scene
#define SCENE_SHORT_DURATION_MS    4000
#define SCENE_LONG_DURATION_MS     8000

// Number of scenes total
#define DEMO_SCENE_COUNT   18

// =============================================================================
// Display Dimensions (for default profile GPU_PROFILE_320x240_DOUBLE)
// =============================================================================
#define DISP_W  320
#define DISP_H  240
#define DISP_STATUS_BAR_H  12   // height of the bottom status bar

// Drawable area height (below status bar)
#define DISP_DRAW_H  (DISP_H - DISP_STATUS_BAR_H)

// =============================================================================
// Cached GPU Capabilities (populated once in scene_boot_init, read-only after)
// =============================================================================
// Capabilities never change at runtime, so scenes use this copy instead of
// querying again.
#ifdef __cplusplus
extern "C" {
#endif
extern uint32_t g_boot_caps;
#ifdef __cplusplus
}
#endif

// =============================================================================
// Debug
// =============================================================================
#define DEMO_SERIAL_BAUD   115200

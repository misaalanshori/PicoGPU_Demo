#pragma once
// debug_overlay.h — Live GPU telemetry overlay and serial debug logging.

#include <stdint.h>
#include <stdbool.h>

// Call once at startup after GPU is initialized.
void debug_overlay_init(void);

// Tell the overlay the size and depth of the active profile, so the status bar
// lands on the bottom edge. Call after every profile switch.
// still_picture: the scene does not redraw the screen. The bar then changes only
// twice a second, because single-buffered profiles show it being redrawn.
void debug_overlay_set_display(int16_t w, int16_t h, bool rgb565_mode, bool still_picture = false);

// Call at the start of each frame (reads frame stats + events + VRAM).
// scene_idx: current scene (0-based), scene_total: total scenes.
void debug_overlay_begin_frame(uint8_t scene_idx, uint8_t scene_total);

// Draw the status bar at the bottom of the screen.
// Must be called after all scene drawing, before gpu_end_frame().
void debug_overlay_draw(void);

// Log a message to serial (printf-style, max 128 chars).
void debug_log(const char *fmt, ...);

// Log a GPU error code by name to serial.
void debug_log_gpu_error(const char *context, uint8_t err);

// Expose last known telemetry for scenes that want to display it inline.
extern uint16_t dbg_render_ms;
extern uint8_t  dbg_ring_peak_pct;
extern uint8_t  dbg_missed_frames;
extern uint32_t dbg_frame_count;
extern uint32_t dbg_vram_used;
extern uint32_t dbg_vram_free;
extern uint8_t  dbg_error_count;   // errors seen since last reset
extern uint8_t  dbg_last_error;    // most recent GPU error code

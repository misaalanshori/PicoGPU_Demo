#pragma once
// gpu_hal.h — ESP32-S3 HAL declarations for PicoGPU host SDK
// Implements gpu_hal_* functions expected by gpu_driver.h.

#include <stdint.h>
#include <stdbool.h>

// Initialise SPI peripheral and all GPIO pins.
// Must be called once in setup() before any gpu_* calls.
void gpu_hal_init(void);

// Change the SPI clocks for commands and for reading responses. The ESP32
// divides 80 MHz by a whole number and rounds down: asking for 24 MHz gives 20.
void gpu_hal_set_spi_clock(uint32_t write_hz, uint32_t read_hz);

// Hardware RESET: pulse RESET LOW for 200 µs, then return HIGH.
void gpu_hal_hardware_reset(void);

// Read the TE (tearing-effect / VBLANK) pin state.
// Returns true when TE is HIGH (inside VBLANK window).
bool gpu_hal_te_high(void);

// Attach an interrupt to the TE pin (RISING edge).
// handler will be called at the start of each VBLANK.
void gpu_hal_attach_te_interrupt(void (*handler)(void));

// Detach the TE interrupt.
void gpu_hal_detach_te_interrupt(void);

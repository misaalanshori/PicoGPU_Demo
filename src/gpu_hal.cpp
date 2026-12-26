// gpu_hal.cpp — ESP32-S3 Arduino SPI HAL for PicoGPU host SDK
// Implements the 6 gpu_hal_* functions declared in gpu_driver.h,
// plus helper functions declared in gpu_hal.h.

#include <Arduino.h>
#include <SPI.h>
#include "driver/gpio.h"
#include "gpu_hal.h"
#include "demo_config.h"

// sdk header (C linkage for the extern declarations)
extern "C" {
#include "gpu_driver.h"
}

// =============================================================================
// Internal state
// =============================================================================

static SPIClass *g_spi = nullptr;
static SPISettings g_spi_settings(GPU_SPI_FREQ_HZ, MSBFIRST, GPU_SPI_MODE);
static SPISettings g_spi_read_settings(GPU_SPI_READ_FREQ_HZ, MSBFIRST, GPU_SPI_MODE);
static const SPISettings *g_spi_active = nullptr;  // settings of the open transaction

// Beginning and ending a transaction takes the Arduino library longer than
// sending a small packet. The GPU is alone on this bus, so the transaction stays
// open until other settings are needed.
static void use_settings(const SPISettings *s) {
    if (s == g_spi_active) return;
    if (g_spi_active) g_spi->endTransaction();
    if (s) g_spi->beginTransaction(*s);
    g_spi_active = s;
}

// =============================================================================
// Public: gpu_hal_init()
// =============================================================================

void gpu_hal_init(void) {
    // Configure control GPIO directions
    pinMode(GPU_PIN_CS,    OUTPUT);
    pinMode(GPU_PIN_DC,    OUTPUT);
    pinMode(GPU_PIN_RESET, OUTPUT);
    pinMode(GPU_PIN_BUSY,  INPUT);
    pinMode(GPU_PIN_TE,    INPUT);

    // Safe idle states
    digitalWrite(GPU_PIN_CS,    HIGH);
    digitalWrite(GPU_PIN_DC,    HIGH);
    digitalWrite(GPU_PIN_RESET, HIGH);

    // Initialise FSPI on the dedicated pins
    g_spi = new SPIClass(FSPI);
    g_spi->begin(GPU_PIN_SCK, GPU_PIN_MISO, GPU_PIN_MOSI, /*ss=*/-1);

    // The default 20 mA drivers are too strong for jumper wires: SCK rings
    // enough to be counted twice. 10 mA is a much closer match to the wire.
    // Must come after begin(), which reconfigures the pins.
    const int outputs[] = { GPU_PIN_SCK, GPU_PIN_MOSI, GPU_PIN_CS, GPU_PIN_DC, GPU_PIN_RESET };
    for (int pin : outputs) gpio_set_drive_capability((gpio_num_t)pin, GPIO_DRIVE_CAP_1);
}

void gpu_hal_set_spi_clock(uint32_t write_hz, uint32_t read_hz) {
    use_settings(nullptr);
    g_spi_settings      = SPISettings(write_hz, MSBFIRST, GPU_SPI_MODE);
    g_spi_read_settings = SPISettings(read_hz, MSBFIRST, GPU_SPI_MODE);
}

// =============================================================================
// Public: gpu_hal_hardware_reset()
// =============================================================================

void gpu_hal_hardware_reset(void) {
    // The GPU ignores pulses that are over by the time it looks, so that
    // crosstalk cannot reset it.
    digitalWrite(GPU_PIN_RESET, LOW);
    delayMicroseconds(200);
    digitalWrite(GPU_PIN_RESET, HIGH);
}

// =============================================================================
// Public: TE pin helpers
// =============================================================================

bool gpu_hal_te_high(void) {
    return digitalRead(GPU_PIN_TE) == HIGH;
}

void gpu_hal_attach_te_interrupt(void (*handler)(void)) {
    attachInterrupt(digitalPinToInterrupt(GPU_PIN_TE), handler, RISING);
}

void gpu_hal_detach_te_interrupt(void) {
    detachInterrupt(digitalPinToInterrupt(GPU_PIN_TE));
}

// =============================================================================
// gpu_hal_* — SDK required functions (extern "C" linkage)
// =============================================================================

extern "C" void gpu_hal_spi_write(const uint8_t *data, uint32_t len) {
    // D/C is already set by the caller (gpu_send_command sets it HIGH for payload)
    // We just stream the bytes.
    use_settings(&g_spi_settings);
    g_spi->transferBytes(data, nullptr, len);
}

extern "C" void gpu_hal_spi_read(uint8_t *buf, uint32_t len) {
    // Clock dummy 0x00 bytes on MOSI while capturing MISO.
    use_settings(&g_spi_read_settings);
    for (uint32_t i = 0; i < len; i++) {
        buf[i] = (uint8_t)g_spi->transfer(0x00);
    }
}

extern "C" void gpu_hal_cs_assert(void) {
    // D/C LOW signals start of command (sync + opcode bytes).
    // The SDK controls D/C through its own write calls; we just assert CS.
    digitalWrite(GPU_PIN_CS, LOW);
}

extern "C" void gpu_hal_cs_deassert(void) {
    digitalWrite(GPU_PIN_CS, HIGH);
}

extern "C" bool gpu_hal_busy(void) {
    return digitalRead(GPU_PIN_BUSY) == HIGH;
}

extern "C" void gpu_hal_delay_us(uint32_t us) {
    delayMicroseconds(us);
}

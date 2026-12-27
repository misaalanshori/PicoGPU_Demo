// link_test.cpp — see link_test.h.

#include "link_test.h"
#include "debug_overlay.h"
#include "demo_config.h"
#include "gpu_hal.h"
#include <Arduino.h>

extern "C" {
#include "gpu_driver.h"
}

// 80 MHz / 40, 16, 10, 8, 6, 5, 4, 3, 2, 1. Above 20 it depends on the wires, and
// above 40 the GPU has to know.
static const uint32_t k_clocks[] = {
    2000000, 5000000, 8000000, 10000000, 13333333, 16000000, 20000000, 26666666, 40000000, 80000000,
};
static const int      k_num_clocks = sizeof(k_clocks) / sizeof(k_clocks[0]);
static const uint32_t k_safe_hz    = 2000000;

static const uint16_t k_packet     = 2048;  // bytes per write probe
#ifndef LINK_TEST_PACKETS
  #define LINK_TEST_PACKETS 40
#endif
static const int      k_scan       = LINK_TEST_PACKETS;      // write probes per clock
static const int      k_confirm    = LINK_TEST_PACKETS * 10; // ... at the chosen clock
static const int      k_read_scan  = LINK_TEST_PACKETS * 8;  // replies per clock (8 bytes each)
static const int      k_give_up    = 3;     // errors after which a clock is out

static uint8_t    s_buf[k_packet];
static LinkReport s_report;

static double mhz(uint32_t hz) { return hz / 1000000.0; }

// Half the packets are pseudo-random. The others are what wiring finds hardest:
// data toggling on every clock, and long runs that end in a single flip.
static void fill_pattern(int n) {
    static uint32_t lfsr = 0x1234567u;
    for (uint16_t i = 0; i < k_packet; i++) {
        switch (n & 3) {
            case 0:  s_buf[i] = (i & 1) ? 0xAA : 0x55; break;
            case 2:  s_buf[i] = (i & 1) ? 0xFF : 0x00; break;
            default:
                lfsr ^= lfsr << 13;
                lfsr ^= lfsr >> 17;
                lfsr ^= lfsr << 5;
                s_buf[i] = (uint8_t)lfsr;
        }
    }
}

// Returns the number of failed probes, giving up early on a hopeless clock.
static int probe_writes(uint32_t hz, int count, int *sent) {
    gpu_hal_set_spi_clock(k_safe_hz, k_safe_hz);
    gpu_set_link_clock(hz < 40000000 ? 40000000 : hz);
    gpu_hal_set_spi_clock(hz, k_safe_hz);
    int bad = 0;
    for (*sent = 0; *sent < count && bad < k_give_up; ++*sent) {
        fill_pattern(*sent);
        if (gpu_link_probe(s_buf, k_packet) != GPU_LINK_OK) bad++;
    }
    return bad;
}

static int probe_reads(uint32_t hz, int count, int *sent) {
    gpu_hal_set_spi_clock(k_safe_hz, hz);
    int bad = 0;
    for (*sent = 0; *sent < count && bad < k_give_up; ++*sent) {
        if (gpu_link_probe(nullptr, 0) != GPU_LINK_OK) bad++;
    }
    return bad;
}

// Index of the fastest clock with no errors at it or at any slower one, or -1.
// Clears s_report.stable if a clock failed although a faster one passed.
static int scan(const char *what, int (*probe)(uint32_t, int, int *), int count) {
    int  best = -1;
    int  failed_in_a_row = 0;
    bool failed = false;
    for (int i = 0; i < k_num_clocks && failed_in_a_row < 2; i++) {
        int sent;
        const int bad = probe(k_clocks[i], count, &sent);
        debug_log("[LINK] %s %4.1f MHz: %d of %d failed", what, mhz(k_clocks[i]), bad, sent);
        if (bad != 0) {
            failed_in_a_row++;
            failed = true;
        } else {
            failed_in_a_row = 0;
            if (failed) s_report.stable = false; else best = i;
        }
    }
    return best;
}

void link_test_use_safe_clock(void) { gpu_hal_set_spi_clock(k_safe_hz, k_safe_hz); }

const LinkReport &link_test_report(void) { return s_report; }

void link_test_run(void) {
    const uint32_t t0 = millis();
    s_report = LinkReport();
    s_report.ran    = true;
    s_report.stable = true;

    int w = scan("write", probe_writes, k_scan);

    // A rare error can slip through the scan, so the clock that will be used
    // has to pass a longer run. If the fastest clock fails it, the limit is
    // simply a bit lower: step down. If a slower one does, clock speed is not
    // the problem.
    int use = w;
    while (use > 0 && k_clocks[use] > GPU_SPI_FREQ_HZ) use--;
    while (use >= 0) {
        int sent;
        const int bad = probe_writes(k_clocks[use], k_confirm, &sent);
        debug_log("[LINK] confirm %4.1f MHz: %d of %d failed (%.1f Mbit)", mhz(k_clocks[use]), bad, sent,
                  sent * (k_packet + 6) * 8 / 1000000.0);
        if (bad == 0) break;
        if (use < w) {
            s_report.stable = false;
            break;
        }
        w = --use;
    }

    const int r = scan("read ", probe_reads, k_read_scan);
    int read_use = r;
    while (read_use > 0 && k_clocks[read_use] > GPU_SPI_READ_FREQ_HZ) read_use--;

    s_report.max_write_hz = w >= 0 ? k_clocks[w] : 0;
    s_report.max_read_hz  = r >= 0 ? k_clocks[r] : 0;
    s_report.write_hz     = use >= 0 ? k_clocks[use] : k_safe_hz;
    s_report.read_hz      = read_use >= 0 ? k_clocks[read_use] : k_safe_hz;
    gpu_hal_set_spi_clock(s_report.write_hz, s_report.read_hz);

    debug_log("[LINK] Fastest error-free: write %.1f MHz, read %.1f MHz (%lu ms)",
              mhz(s_report.max_write_hz), mhz(s_report.max_read_hz), (unsigned long)(millis() - t0));
    debug_log("[LINK] For a dependable link, run at least one step below the fastest.");
    debug_log("[LINK] Using: write %.1f MHz, read %.1f MHz", mhz(s_report.write_hz), mhz(s_report.read_hz));
    const bool slow = s_report.max_write_hz < GPU_SPI_FREQ_HZ || s_report.max_read_hz < GPU_SPI_READ_FREQ_HZ;
    if (w < 0 || r < 0 || !s_report.stable) {
        debug_log("[LINK] WARNING: packets are lost at any clock. The wires ring or pick up");
        debug_log("[LINK]   noise: shorten them, run a ground wire next to SCK, or put");
        debug_log("[LINK]   33-47 ohm in series with SCK, MOSI and CS at the ESP32.");
    } else if (slow) {
        debug_log("[LINK] WARNING: this wiring cannot run at the configured speed; using a slower one.");
    }
}

#pragma once
// link_test.h — measures the SPI wiring at boot, no instruments needed.
//
// Sends test packets at each clock the ESP32 can generate and counts how many
// the GPU receives intact, with retries switched off. Then selects the clocks
// the demo runs at: the configured ones if they are error-free on this wiring,
// otherwise the fastest that are.
//
// Two kinds of bad wiring look different. If edges are too slow, errors start
// above some clock and slower ones are dependable. If the wires ring or pick up
// noise, single packets fail at any clock and slowing down does not help; that
// is reported as not stable.

#include <stdbool.h>
#include <stdint.h>

struct LinkReport {
    bool     ran;
    bool     stable;        // false: errors that do not depend on the clock
    uint32_t max_write_hz;  // fastest error-free clock found, 0 = none
    uint32_t max_read_hz;
    uint32_t write_hz;      // clocks now in use
    uint32_t read_hz;
};

// Clocks slow enough to talk to the GPU before the wiring has been measured.
void link_test_use_safe_clock(void);

// Run the test (about a second) and apply the result. The GPU must be ready.
void link_test_run(void);

const LinkReport &link_test_report(void);

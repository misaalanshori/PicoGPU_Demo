#pragma once
// benchmark.h — how long the GPU takes for its commands.
// Compiled into setup() with -DDEMO_BENCHMARK (pio run -e benchmark). The
// simulator runs the same code, so the two can be compared.

void benchmark_run(void);

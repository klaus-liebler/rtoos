// SPDX-License-Identifier: MIT
//
// Cortex-M7 measurement without caches (RTOS_PERFCMP_CACHES_OFF): board::init() turns I- and
// D-cache on; this turns both off again before the benchmark starts. Every kernel image of
// performance_comparisons calls kbench_after_board_init() right after board::init().
#include "rtos/port/cm7/cache.hpp"

extern "C" void kbench_after_board_init() noexcept {
    rtos::port::cm7::cache::disable_dcache();
    rtos::port::cm7::cache::disable_icache();
}

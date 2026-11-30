// SPDX-License-Identifier: MIT
//
// Kernel footprint, baseline: the board start-up (clocks, console) without any kernel.
// size_rto5s.cpp and size_freertos.cpp run the same application on top of it; their image
// minus this one is the share of the kernel (performance_comparisons/README.md).
#include "board/fcu.hpp"

extern "C" {
// the vector table names the handlers of a kernel; without one they stay empty
void SVC_Handler() noexcept {}
void PendSV_Handler() noexcept {}
void SysTick_Handler() noexcept {}
}

volatile unsigned counter = 0;

int main() {
    board::init();
    board::print("SIZE RESULT: PASS\n");
    board::flush();
    for (;;) {
        counter = counter + 1;
    }
}

// SPDX-License-Identifier: MIT
//
// Board start-up, console and USB clock for the TinyUSB image (usb_footprint_tinyusb.c is C).
#include <cstdint>
#include <cstring>

#include "board/fcu.hpp"

extern "C" {
/// CMSIS' core clock variable: TinyUSB's DWC2 driver reads it (PHY turnaround time).
std::uint32_t SystemCoreClock = board::sysclk_hz;
void perfcmp_tinyusb_main(void);
void perfcmp_print(const char* text) {
    board::print({text, std::strlen(text)});
    board::flush();
}
void perfcmp_usb_clock(void) { board::init_usb(); }
}

int main() {
    board::init();
    perfcmp_tinyusb_main();
}

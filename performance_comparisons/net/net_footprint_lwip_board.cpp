// SPDX-License-Identifier: MIT
//
// The board start-up and console for the lwIP image (net_footprint_lwip.c is C).
#include <cstring>

#include "board/fcu.hpp"

extern "C" {
void perfcmp_lwip_main(void);
void perfcmp_print(const char* text) {
    board::print({text, std::strlen(text)});
    board::flush();
}
}

int main() {
    board::init();
    perfcmp_lwip_main();
}

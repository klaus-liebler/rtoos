// SPDX-License-Identifier: MIT
//
// CPU load of the network loop, the same for both on-the-wire images (net_bench_rto5s.cpp,
// net_bench_lwip.cpp): every pass of the polling loop is timed with DWT_CYCCNT; the cheapest pass
// seen is the idle cost, and what a pass takes beyond it counts as network work. Every 2 s the
// console shows the share of the CPU that went into network work ("NET LOAD").
#pragma once

#include <cstdint>

#include "board/chip.hpp"
#include "board/fcu.hpp"

namespace net_load {

class Meter {
public:
    void pass_begin() noexcept { start_ = board::CycleCounter::now(); }
    void pass_end() noexcept {
        const std::uint32_t now = board::CycleCounter::now();
        const std::uint32_t pass = now - start_;
        idle_ = pass < idle_ ? pass : idle_;
        busy_ += pass - idle_;
        if (now - window_start_ >= window_cycles) {
            const std::uint32_t total = now - window_start_;
            const std::uint32_t permille = static_cast<std::uint32_t>(busy_ * 1000 / total);
            board::print("NET LOAD ");
            board::print_dec(permille / 10);
            board::print(".");
            board::print_dec(permille % 10);
            board::print(" %\n");
            busy_ = 0;
            window_start_ = now;
        }
    }

private:
    static constexpr std::uint32_t window_cycles = board::sysclk_hz * 2;
    std::uint32_t start_ = 0;
    std::uint32_t idle_ = UINT32_MAX;
    std::uint64_t busy_ = 0;
    std::uint32_t window_start_ = board::CycleCounter::now();
};

}  // namespace net_load

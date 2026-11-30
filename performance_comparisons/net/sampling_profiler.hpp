// SPDX-License-Identifier: MIT
//
// Statistical profiler for the on-the-wire images (no kernel there, SysTick is free): SysTick
// samples the interrupted PC at `rate_hz` from `start_ms` after boot for `samples` samples, then
// the image prints them as "PROF <hex>" lines; performance_comparisons/profile.py maps them to
// functions (addr2line) and lists where the time goes.
//
// The main loop runs on MSP (no threads), so the interrupted PC is the 7th word of the exception
// frame SysTick finds on the stack.
#pragma once

#include <array>
#include <cstdint>

#include "board/chip.hpp"
#include "board/fcu.hpp"

namespace profiler {

inline constexpr std::uint32_t rate_hz = 2000;
inline constexpr std::uint32_t samples = 6000;  // 3 s: inside the traffic of profile.py
inline std::array<std::uint32_t, samples> pcs{};
inline volatile std::uint32_t taken = 0;
inline volatile bool armed = false;

/// SysTick at rate_hz (processor clock), interrupt priority low.
inline void start() noexcept {
    constexpr std::uint32_t reload = board::sysclk_hz / rate_hz - 1;
    *reinterpret_cast<volatile std::uint32_t*>(0xE000'E014) = reload;  // SYST_RVR
    *reinterpret_cast<volatile std::uint32_t*>(0xE000'E018) = 0;       // SYST_CVR
    *reinterpret_cast<volatile std::uint32_t*>(0xE000'E010) = 0x7;     // CLKSOURCE | TICKINT | ENABLE
    armed = true;
}

/// From SysTick_Handler: `frame` is the stacked exception frame (MSP).
inline void sample(const std::uint32_t* frame) noexcept {
    if (armed && taken < samples) {
        pcs[taken] = frame[6];
        taken = taken + 1;
    }
}

/// Print the samples once all are taken (call from the main loop; returns true when done).
inline bool dump_when_full() noexcept {
    static bool done = false;
    if (done || taken < samples) {
        return done;
    }
    done = true;
    armed = false;
    for (std::uint32_t pc : pcs) {
        board::print("PROF ");
        board::print_hex(pc);
        board::print("\n");
    }
    board::print("PROF END\n");
    return true;
}

}  // namespace profiler

/// SysTick_Handler for an image with the profiler: hands the stacked frame to profiler::sample().
#define PERFCMP_PROFILER_SYSTICK_HANDLER                                                  \
    extern "C" [[gnu::naked]] void SysTick_Handler() noexcept {                           \
        __asm volatile("mrs r0, msp \n b %0" ::"i"(&perfcmp_profiler_sample) : "r0");  \
    }

extern "C" inline void perfcmp_profiler_sample(const std::uint32_t* frame) noexcept { profiler::sample(frame); }

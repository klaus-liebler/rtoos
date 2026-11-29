// SPDX-License-Identifier: MIT
//
// Independent watchdog of the STM32F1 and STM32F4 (RM0008 rev 21 chapter 19, RM0090 chapter 21;
// same registers KR, PR, RLR, SR at the same address 0x4000'3000): once started it cannot be
// stopped; it resets the chip unless kick() comes in time. It runs from the LSI, whose frequency
// the datasheet only bounds - so the timeout is a range. The chip bindings (stm32f1::Iwdg,
// stm32f4::Iwdg) supply the LSI limits of their datasheet:
//
//   using Watchdog = Iwdg<{.pclk1_hz = clocks.pclk1_hz(), .timeout_ms = 2000}>;
//   Watchdog::start();                         // the LSI starts with it
//   ... Watchdog::kick();                       // at least every timeout_ms
//
// The configuration is computed at compile time: prescaler and reload such that the watchdog
// fires no earlier than timeout_ms even with the fastest LSI; with the slowest it fires after
// at most latest_ms().
//
// Errata "RVU/PVU flag not cleared at low APB clock frequency" (STM32F1: ES096 2.7.1/2.7.2,
// STM32F4: ES0182 2.8.3/2.8.4): PCLK1 must be above twice the IWDG clock - checked at compile
// time. The Stop-mode errata of both chips: Stop mode is not used.
#pragma once

#include <cstdint>

#include "rtos/port/cortex_m/registers.hpp"

namespace rtos::port::stm32 {

/// The watchdog of a chip: its address and the LSI bounds of the datasheet.
struct IwdgHw {
    std::uintptr_t base;
    std::uint32_t lsi_min_hz;
    std::uint32_t lsi_max_hz;
};

struct IwdgConfig {
    std::uint32_t pclk1_hz;
    std::uint32_t timeout_ms;  ///< the earliest the watchdog may fire
};

struct IwdgRegisters {
    std::uint32_t pr = 0, rlr = 0;
    bool valid = false;
    std::uint32_t lsi_min_hz = 1, lsi_max_hz = 1;
    /// Reset after this long without kick() at the slowest LSI.
    [[nodiscard]] constexpr std::uint32_t latest_ms() const noexcept {
        return static_cast<std::uint32_t>((4ull << pr) * (rlr + 1) * 1000 / lsi_min_hz);
    }
    [[nodiscard]] constexpr std::uint32_t earliest_ms() const noexcept {
        return static_cast<std::uint32_t>((4ull << pr) * (rlr + 1) * 1000 / lsi_max_hz);
    }
};

/// The smallest prescaler (/4 .. /256) whose 12-bit reload reaches `timeout_ms` at the fastest
/// LSI.
[[nodiscard]] constexpr IwdgRegisters iwdg_registers(std::uint32_t timeout_ms, std::uint32_t lsi_min_hz,
                                                     std::uint32_t lsi_max_hz) noexcept {
    for (std::uint32_t pr = 0; pr <= 6; ++pr) {
        const std::uint64_t div = 4ull << pr;
        const std::uint64_t ticks = (static_cast<std::uint64_t>(timeout_ms) * lsi_max_hz + div * 1000 - 1) / (div * 1000);
        if (ticks >= 1 && ticks <= 4096) {
            return {pr, static_cast<std::uint32_t>(ticks - 1), true, lsi_min_hz, lsi_max_hz};
        }
    }
    return {};
}

template <IwdgHw Hw, IwdgConfig Config>
class Iwdg {
    static constexpr IwdgRegisters regs = iwdg_registers(Config.timeout_ms, Hw.lsi_min_hz, Hw.lsi_max_hz);
    static_assert(regs.valid, "IWDG timeout too long for prescaler 256 and reload 4095 at the fastest LSI");
    static_assert(Config.pclk1_hz > 2 * Hw.lsi_max_hz,
                  "PCLK1 not above twice the LSI (RVU/PVU errata: ES096 2.7.1/2.7.2, ES0182 2.8.3/2.8.4)");

    using KR = cortex_m::Reg<Hw.base + 0x00>;
    using PR = cortex_m::Reg<Hw.base + 0x04>;
    using RLR = cortex_m::Reg<Hw.base + 0x08>;
    using SR = cortex_m::Reg<Hw.base + 0x0C>;

public:
    static constexpr IwdgRegisters registers = regs;

    static void start() noexcept {
        KR::write(0xCCCC);  // start (and with it the LSI)
        KR::write(0x5555);  // PR and RLR writable
        PR::write(regs.pr);
        RLR::write(regs.rlr);
        for (std::uint32_t i = 0; i < 100'000 && SR::read() != 0; ++i) {  // PVU/RVU: values taken over
        }
        KR::write(0xAAAA);
    }

    static void kick() noexcept { KR::write(0xAAAA); }
};

}  // namespace rtos::port::stm32

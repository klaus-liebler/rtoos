// SPDX-License-Identifier: MIT
//
// The clock tree as one compile-time value. Every frequency a driver needs (HCLK, PCLK1/2,
// timer clocks) is derived from it at compile time, every limit is checked there (static_assert),
// and configure_clocks<Tree>() only writes the precomputed register values in the order RM0090
// requires: voltage scale, flash wait states, HSE, PLL, switch-over.
//
//   // HSE 8 MHz crystal / 4 = 2 MHz VCO input (least jitter), x 168 = 336 MHz, / 2 = 168 MHz
//   // SYSCLK, / 7 = 48 MHz; APB1 / 4 = 42 MHz, APB2 / 2 = 84 MHz (the defaults)
//   inline constexpr rcc::ClockTree clocks{.pll_source = rcc::PllSource::Hse, .hse_hz = 8'000'000,
//                                          .pll_m = 4, .pll_n = 168, .pll_p = 2, .pll_q = 7};
//   if (!rcc::configure_clocks<clocks>()) { ... HSE did not start ... }
//   constexpr UartConfig console{.kernel_hz = clocks.pclk2_hz(), .baud = 115'200};
//
// Limits - where sources disagree, the stricter value:
//   * RM0090 Rev 22 7.3.2 RCC_PLLCFGR: VCO input 1..2 MHz (PLLM 2..63; CubeMX: 0.95..2.1 MHz),
//     VCO output 100..432 MHz (PLLN 50..432), PLLP 2/4/6/8, PLLQ 2..15, the 48 MHz domain (USB OTG
//     FS, SDIO, RNG) at most 48 MHz.
//   * STM32CubeMX database (RCC-STM32F417-rcc_v1_0): SYSCLK = HCLK <= 168 MHz, APB1 <= 42 MHz,
//     APB2 <= 84 MHz.
//   * DS8626 Rev 12: HSE crystal 4..26 MHz (Table 33), external clock 1..50 MHz (Table 32).
//   * Flash wait states: RM0090 Table 11 at VDD 2.7..3.6 V (flash.hpp).
//   * Voltage scale: PWR_CR.VOS (bit 14, missing in the SVD) = 1, scale 1, is needed above
//     144 MHz; it is the reset value (RM0090 5.4.1) and is written anyway before the PLL starts.
//
// Silicon erratum ES0182 2.2.1 "ART Accelerator prefetch queue instruction is not supported":
// revision A only - flash.hpp turns prefetch and caches on.
#pragma once

#include <cstdint>

#include "rtos/port/stm32f4/chip.hpp"
#include "rtos/port/stm32f4/flash.hpp"
#include "rtos/port/stm32f4/rcc.hpp"

namespace rtos::port::stm32f4::rcc {

enum class SysclkSource : std::uint8_t { Hsi, Hse, Pll };
enum class PllSource : std::uint8_t { Hsi, Hse };

struct ClockTree {
    SysclkSource sysclk = SysclkSource::Pll;
    PllSource pll_source = PllSource::Hsi;
    std::uint32_t hse_hz = 0;      ///< the board's crystal or oscillator (0: none)
    bool hse_bypass = false;       ///< HSE from an external clock on OSC_IN instead of a crystal
    std::uint32_t pll_m = 8;       ///< 2..63: VCO input = PLL input / M, 1..2 MHz
    std::uint32_t pll_n = 168;     ///< 50..432: VCO = VCO input x N, 100..432 MHz
    std::uint32_t pll_p = 2;       ///< 2, 4, 6, 8: SYSCLK = VCO / P
    std::uint32_t pll_q = 7;       ///< 2..15: 48 MHz domain = VCO / Q
    std::uint32_t ahb_div = 1;     ///< 1, 2, 4, 8, 16, 64, 128, 256, 512
    std::uint32_t apb1_div = 4;    ///< 1, 2, 4, 8, 16 (PCLK1 <= 42 MHz)
    std::uint32_t apb2_div = 2;    ///< 1, 2, 4, 8, 16 (PCLK2 <= 84 MHz)

    [[nodiscard]] constexpr bool uses_hse() const noexcept {
        return sysclk == SysclkSource::Hse || (sysclk == SysclkSource::Pll && pll_source == PllSource::Hse);
    }
    [[nodiscard]] constexpr std::uint32_t pll_input_hz() const noexcept {
        return pll_source == PllSource::Hse ? hse_hz : hsi_hz;
    }
    [[nodiscard]] constexpr std::uint32_t vco_input_hz() const noexcept { return pll_m == 0 ? 0 : pll_input_hz() / pll_m; }
    [[nodiscard]] constexpr std::uint64_t vco_hz() const noexcept {
        return static_cast<std::uint64_t>(vco_input_hz()) * pll_n;
    }
    [[nodiscard]] constexpr std::uint32_t pll_hz() const noexcept {
        return pll_p == 0 ? 0 : static_cast<std::uint32_t>(vco_hz() / pll_p);
    }
    [[nodiscard]] constexpr std::uint32_t pll48_hz() const noexcept {
        return pll_q == 0 ? 0 : static_cast<std::uint32_t>(vco_hz() / pll_q);
    }
    [[nodiscard]] constexpr std::uint32_t sysclk_hz() const noexcept {
        switch (sysclk) {
            case SysclkSource::Hsi: return hsi_hz;
            case SysclkSource::Hse: return hse_hz;
            case SysclkSource::Pll: return pll_hz();
        }
        return 0;
    }
    [[nodiscard]] constexpr std::uint32_t hclk_hz() const noexcept { return sysclk_hz() / ahb_div; }
    [[nodiscard]] constexpr std::uint32_t pclk1_hz() const noexcept { return hclk_hz() / apb1_div; }
    [[nodiscard]] constexpr std::uint32_t pclk2_hz() const noexcept { return hclk_hz() / apb2_div; }
    /// Timer clocks: PCLK if its prescaler is 1, else 2 x PCLK (RM0090 7.2). timer1_hz: TIM2-5,
    /// 6, 7, 12-14 (APB1), timer2_hz: TIM1, 8-11 (APB2).
    [[nodiscard]] constexpr std::uint32_t timer1_hz() const noexcept { return apb1_div == 1 ? pclk1_hz() : 2 * pclk1_hz(); }
    [[nodiscard]] constexpr std::uint32_t timer2_hz() const noexcept { return apb2_div == 1 ? pclk2_hz() : 2 * pclk2_hz(); }
    [[nodiscard]] constexpr std::uint32_t wait_states() const noexcept { return flash::wait_states(hclk_hz()); }

    [[nodiscard]] static constexpr std::uint32_t hpre(std::uint32_t div) noexcept {
        switch (div) {
            case 1: return 0x0;
            case 2: return 0x8;
            case 4: return 0x9;
            case 8: return 0xA;
            case 16: return 0xB;
            case 64: return 0xC;
            case 128: return 0xD;
            case 256: return 0xE;
            case 512: return 0xF;
            default: return 0xFF;  // invalid
        }
    }
    [[nodiscard]] static constexpr std::uint32_t ppre(std::uint32_t div) noexcept {
        switch (div) {
            case 1: return 0x0;
            case 2: return 0x4;
            case 4: return 0x5;
            case 8: return 0x6;
            case 16: return 0x7;
            default: return 0xFF;  // invalid
        }
    }

    /// The limits (RM0090, CubeMX, DS8626) as one predicate - the host tests check it case by case.
    [[nodiscard]] constexpr bool valid() const noexcept {
        const bool hse_ok = !uses_hse() || (hse_bypass ? hse_hz >= 1'000'000 && hse_hz <= 50'000'000
                                                       : hse_hz >= 4'000'000 && hse_hz <= 26'000'000);
        const bool pll_ok = sysclk != SysclkSource::Pll ||
                            (pll_m >= 2 && pll_m <= 63 && pll_n >= 50 && pll_n <= 432 &&
                             (pll_p == 2 || pll_p == 4 || pll_p == 6 || pll_p == 8) && pll_q >= 2 && pll_q <= 15 &&
                             pll_input_hz() % pll_m == 0 && vco_input_hz() >= 1'000'000 &&
                             vco_input_hz() <= 2'000'000 && vco_hz() >= 100'000'000 && vco_hz() <= 432'000'000 &&
                             pll48_hz() <= 48'000'000);
        return hse_ok && pll_ok && sysclk_hz() <= 168'000'000 && hpre(ahb_div) != 0xFF && ppre(apb1_div) != 0xFF &&
               ppre(apb2_div) != 0xFF && pclk1_hz() <= 42'000'000 && pclk2_hz() <= 84'000'000;
    }

    /// RCC_PLLCFGR: PLLM 5:0, PLLN 14:6, PLLP 17:16 ((P / 2) - 1), PLLSRC 22, PLLQ 27:24.
    [[nodiscard]] constexpr std::uint32_t pllcfgr() const noexcept {
        return (pll_m << pllcfgr_pllm_pos) | (pll_n << pllcfgr_plln_pos) | ((pll_p / 2 - 1) << pllcfgr_pllp_pos) |
               (pll_source == PllSource::Hse ? pllcfgr_pllsrc : 0u) | (pll_q << pllcfgr_pllq_pos);
    }
    /// RCC_CFGR without SW: HPRE 7:4, PPRE1 12:10, PPRE2 15:13.
    [[nodiscard]] constexpr std::uint32_t cfgr() const noexcept {
        return (hpre(ahb_div) << cfgr_hpre_pos) | (ppre(apb1_div) << cfgr_ppre1_pos) | (ppre(apb2_div) << cfgr_ppre2_pos);
    }
};

/// How long configure_clocks() waits for the HSE: polls of HSERDY at the 16 MHz HSI, several
/// times the crystal start-up time (DS8626 Table 33: typically 2 ms); an oscillator (bypass) is
/// at once.
inline constexpr std::uint32_t hse_start_polls = 400'000;

namespace detail {
using PWR_CR = PReg<0x0000'7000 + 0x00>;
inline constexpr std::uint32_t pwr_cr_vos = 1u << 14;  // RM0090 5.4.1 (not in the SVD)
}  // namespace detail

/// Set up the clock tree `T` (from reset or from the HSI). Everything checked at compile time.
/// False if the HSE did not start: SYSCLK then stays on the HSI (16 MHz), nothing else changed.
template <ClockTree T>
[[nodiscard]] bool configure_clocks() noexcept {
    static_assert(T.valid(), "clock tree outside the RM0090 / CubeMX / DS8626 limits");
    static_assert(!T.uses_hse() || T.hse_hz != 0, "an HSE clock tree needs hse_hz");
    constexpr std::uint32_t cfgr = T.cfgr();
    constexpr std::uint32_t pllcfgr = T.pllcfgr();

    use_hsi();
    if constexpr (T.uses_hse()) {
        if (!enable_hse(T.hse_bypass, hse_start_polls)) {
            return false;
        }
    }
    // voltage scale 1 (the reset value) before the PLL runs: needed above 144 MHz
    enable(gate::pwr);
    detail::PWR_CR::set(detail::pwr_cr_vos);
    flash::set_latency(T.wait_states() > flash::wait_states(hsi_hz) ? T.wait_states() : flash::wait_states(hsi_hz));
    // prescalers first (HCLK then still HSI), so PCLK1/2 never exceed their limits on the switch
    CFGR::write(cfgr | sw_hsi);
    if constexpr (T.sysclk == SysclkSource::Pll) {
        CR::clear(cr_pllon);
        while ((CR::read() & cr_pllrdy) != 0) {
        }
        PLLCFGR::write(pllcfgr);
        CR::set(cr_pllon);
        while ((CR::read() & cr_pllrdy) == 0) {
        }
        use_pll();
    } else if constexpr (T.sysclk == SysclkSource::Hse) {
        CFGR::write(cfgr | sw_hse);
        while ((CFGR::read() & cfgr_sws_msk) != (sw_hse << cfgr_sws_pos)) {
        }
    }
    flash::set_latency(T.wait_states());
    return true;
}

}  // namespace rtos::port::stm32f4::rcc

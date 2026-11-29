// SPDX-License-Identifier: MIT
//
// STM32F407 reset and clock control: oscillators (HSI, HSE), the main PLL, peripheral clock
// gates (RM0090 Rev 22 chapter 7 "RCC for STM32F405xx/07xx and STM32F415xx/17xx"; addresses and
// bits: ST's SVD STM32F407.svd).
//
// Like the F1 the F4 has no kernel clock multiplexers for the peripherals used here: every
// peripheral runs from its bus clock (PCLK1, PCLK2), the timers from 2 x PCLK when that bus is
// divided.
#pragma once

#include <cstdint>

#include "rtos/port/stm32/rcc.hpp"
#include "rtos/port/stm32f4/chip.hpp"

namespace rtos::port::stm32f4::rcc {

inline constexpr std::uintptr_t base = periph_base + 0x0002'3800;

using CR = PReg<0x0002'3800 + 0x00>;        // reset 0x0000'0083: HSI on
using PLLCFGR = PReg<0x0002'3800 + 0x04>;   // reset 0x2400'3010
using CFGR = PReg<0x0002'3800 + 0x08>;      // reset 0: SYSCLK = HSI, no prescalers
using AHB1RSTR = PReg<0x0002'3800 + 0x10>;
using APB1RSTR = PReg<0x0002'3800 + 0x20>;
using APB2RSTR = PReg<0x0002'3800 + 0x24>;
using AHB1ENR = PReg<0x0002'3800 + 0x30>;   // reset 0x0010'0000: CCM data RAM clock on
using APB1ENR = PReg<0x0002'3800 + 0x40>;
using APB2ENR = PReg<0x0002'3800 + 0x44>;
using CSR = PReg<0x0002'3800 + 0x74>;

inline constexpr std::uint32_t cr_hsion = 1u << 0, cr_hsirdy = 1u << 1;
inline constexpr std::uint32_t cr_hseon = 1u << 16, cr_hserdy = 1u << 17, cr_hsebyp = 1u << 18;
inline constexpr std::uint32_t cr_pllon = 1u << 24, cr_pllrdy = 1u << 25;
inline constexpr std::uint32_t pllcfgr_pllm_pos = 0, pllcfgr_plln_pos = 6, pllcfgr_pllp_pos = 16,
                               pllcfgr_pllsrc = 1u << 22, pllcfgr_pllq_pos = 24;
inline constexpr std::uint32_t cfgr_sw_msk = 3u << 0, cfgr_sws_pos = 2, cfgr_sws_msk = 3u << cfgr_sws_pos;
inline constexpr std::uint32_t sw_hsi = 0, sw_hse = 1, sw_pll = 2;
inline constexpr std::uint32_t cfgr_hpre_pos = 4, cfgr_ppre1_pos = 10, cfgr_ppre2_pos = 13;
inline constexpr std::uint32_t apb1enr_pwren = 1u << 28;
inline constexpr std::uint32_t csr_lsion = 1u << 0, csr_lsirdy = 1u << 1, csr_rmvf = 1u << 24;
/// Reset flags in RCC_CSR (cleared by RMVF): BOR, pin, power-on, software, IWDG, WWDG, low power.
inline constexpr std::uint32_t csr_borrstf = 1u << 25, csr_pinrstf = 1u << 26, csr_porrstf = 1u << 27,
                               csr_sftrstf = 1u << 28, csr_iwdgrstf = 1u << 29, csr_wwdgrstf = 1u << 30,
                               csr_lpwrrstf = 1u << 31;

/// Run SYSCLK from the HSI (the reset state; also the safe state to reconfigure the PLL from).
inline void use_hsi() noexcept {
    CR::set(cr_hsion);
    while ((CR::read() & cr_hsirdy) == 0) {
    }
    CFGR::write((CFGR::read() & ~cfgr_sw_msk) | sw_hsi);
    while ((CFGR::read() & cfgr_sws_msk) != (sw_hsi << cfgr_sws_pos)) {
    }
}

/// Start the HSE: a crystal, or with `bypass` an external clock on OSC_IN. False if it does
/// not become ready within `max_polls` reads (no crystal, oscillator dead): the caller falls
/// back to the HSI.
inline bool enable_hse(bool bypass, std::uint32_t max_polls) noexcept {
    CR::clear(cr_hseon);
    CR::write((CR::read() & ~cr_hsebyp) | (bypass ? cr_hsebyp : 0u));
    CR::set(cr_hseon);
    for (std::uint32_t i = 0; i < max_polls; ++i) {
        if ((CR::read() & cr_hserdy) != 0) {
            return true;
        }
    }
    CR::clear(cr_hseon);
    return false;
}

inline void use_pll() noexcept {
    CFGR::write((CFGR::read() & ~cfgr_sw_msk) | sw_pll);
    while ((CFGR::read() & cfgr_sws_msk) != (sw_pll << cfgr_sws_pos)) {
    }
}

/// The LSI (IWDG clock).
inline void enable_lsi() noexcept {
    CSR::set(csr_lsion);
    while ((CSR::read() & csr_lsirdy) == 0) {
    }
}

/// The reset flags (RCC_CSR bits 25..31), then cleared - why the chip started.
[[nodiscard]] inline std::uint32_t take_reset_flags() noexcept {
    const std::uint32_t flags = CSR::read() & 0xFE00'0000u;
    CSR::set(csr_rmvf);
    return flags;
}

// ---- peripheral clock gates (RCC_AHB1ENR/APB1ENR/APB2ENR, resets AHB1RSTR/APB1RSTR/APB2RSTR) -

using stm32::rcc::Gate;
using stm32::rcc::disable, stm32::rcc::enable, stm32::rcc::reset;

namespace detail {
inline constexpr std::uintptr_t ahb1_enr = base + 0x30, ahb1_rstr = base + 0x10;
inline constexpr std::uintptr_t apb1_enr = base + 0x40, apb1_rstr = base + 0x20;
inline constexpr std::uintptr_t apb2_enr = base + 0x44, apb2_rstr = base + 0x24;
[[nodiscard]] constexpr Gate ahb1(std::uint8_t bit) noexcept { return {ahb1_enr, ahb1_rstr, bit}; }
[[nodiscard]] constexpr Gate apb1(std::uint8_t bit) noexcept { return {apb1_enr, apb1_rstr, bit}; }
[[nodiscard]] constexpr Gate apb2(std::uint8_t bit) noexcept { return {apb2_enr, apb2_rstr, bit}; }
}  // namespace detail

/// RCC_AHB1ENR.GPIOxEN = bit x (the GPIO ports' clocks, gpio.hpp).
inline constexpr std::uintptr_t gpio_clock_enr = detail::ahb1_enr;

namespace gate {
using detail::ahb1, detail::apb1, detail::apb2;
inline constexpr Gate dma1 = ahb1(21), dma2 = ahb1(22), crc = ahb1(12), bkpsram = ahb1(18);
inline constexpr Gate tim2 = apb1(0), tim3 = apb1(1), tim4 = apb1(2), tim5 = apb1(3), wwdg = apb1(11),
                      spi2 = apb1(14), spi3 = apb1(15), usart2 = apb1(17), usart3 = apb1(18), uart4 = apb1(19),
                      uart5 = apb1(20), i2c1 = apb1(21), i2c2 = apb1(22), i2c3 = apb1(23), can1 = apb1(25),
                      can2 = apb1(26), pwr = apb1(28);
inline constexpr Gate tim1 = apb2(0), tim8 = apb2(1), usart1 = apb2(4), usart6 = apb2(5), spi1 = apb2(12),
                      syscfg = apb2(14);
}  // namespace gate

}  // namespace rtos::port::stm32f4::rcc

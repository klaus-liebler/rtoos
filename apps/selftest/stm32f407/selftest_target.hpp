// SPDX-License-Identifier: MIT
//
// Self-test target: bare STM32F407xE (Cortex-M4F), no board package - the self-test sets up what it
// needs itself: SYSCLK 168 MHz from the HSI (no HSE needed: the emulators and any board run it),
// console USART1 on PA9 (TX) / PA10 (RX) at 115200 baud. Spare interrupts: TIM2, TIM3, TIM4, TIM5
// (software-triggered).
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "rtos/port/cm4/port.hpp"
#include "rtos/port/stm32f4/chip.hpp"
#include "rtos/port/stm32f4/clocks.hpp"

namespace target {

namespace f4 = rtos::port::stm32f4;

/// HSI 16 MHz / 8 = 2 MHz x 168 = 336 MHz VCO, / 2 = 168 MHz (5 wait states), APB1 42, APB2 84 MHz.
inline constexpr f4::rcc::ClockTree clocks{.pll_m = 8, .pll_n = 168, .pll_p = 2, .pll_q = 7};
static_assert(clocks.sysclk_hz() == 168'000'000 && clocks.pclk1_hz() == 42'000'000 && clocks.pclk2_hz() == 84'000'000);

using Port = rtos::port::cm4::Cm4Port;
inline constexpr std::uint32_t sysclk_hz = clocks.sysclk_hz();
inline constexpr std::string_view name = "STM32F407 (bare chip)";

inline constexpr std::array<unsigned, 4> spare_irqs{
    static_cast<unsigned>(f4::Irq::TIM2), static_cast<unsigned>(f4::Irq::TIM3),
    static_cast<unsigned>(f4::Irq::TIM4), static_cast<unsigned>(f4::Irq::TIM5)};

void init() noexcept;
void print(std::string_view text) noexcept;
void print_dec(std::uint32_t value) noexcept;
void print_hex(std::uint32_t value) noexcept;
void flush() noexcept;
inline void led_toggle() noexcept {}

}  // namespace target

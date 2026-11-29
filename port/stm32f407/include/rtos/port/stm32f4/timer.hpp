// SPDX-License-Identifier: MIT
//
// STM32F407 general-purpose timers TIM2-5: the shared STM32 driver (stm32/timer.hpp) with the
// F407's instances (RM0090 Rev 22 chapter 18; addresses, clock gates, IRQ numbers: SVD
// STM32F407.svd). TIM2 and TIM5 count 32 bit, TIM3/4 16 bit; TIMx_DCR/DMAR at 0x48/0x4C.
//
//   using Tick = Timer<TimerId::Tim2, {.kernel_hz = clocks.timer1_hz(), .update_hz = 1'000}>;
//
// Kernel clock: ClockTree::timer1_hz() (APB1). Errata (ES0182 2.7.x): break, TRGO, compare at
// counter reset - the driver uses none of these features.
#pragma once

#include <cstdint>

#include "rtos/port/stm32/timer.hpp"
#include "rtos/port/stm32f4/chip.hpp"
#include "rtos/port/stm32f4/rcc.hpp"

namespace rtos::port::stm32f4 {

using stm32::timer_encoder_ccmr1, stm32::timer_registers, stm32::timer_update_mhz, stm32::timer_update_within_1_percent;
using stm32::EncoderMode, stm32::TimerConfig, stm32::TimerRegisters;

enum class TimerId : std::uint8_t { Tim2, Tim3, Tim4, Tim5 };

[[nodiscard]] consteval stm32::TimerHw timer_hw(TimerId id) {
    // base, gate, update IRQ, channels, 32 bit, advanced (BDTR), DBSS, DCR offset
    switch (id) {
        case TimerId::Tim2: return {periph_base + 0x0000'0000, rcc::gate::tim2, 28, 4, true, false, false, 0x048};
        case TimerId::Tim3: return {periph_base + 0x0000'0400, rcc::gate::tim3, 29, 4, false, false, false, 0x048};
        case TimerId::Tim4: return {periph_base + 0x0000'0800, rcc::gate::tim4, 30, 4, false, false, false, 0x048};
        case TimerId::Tim5: return {periph_base + 0x0000'0C00, rcc::gate::tim5, 50, 4, true, false, false, 0x048};
    }
    return {};
}

template <TimerId Id, TimerConfig Config>
using Timer = stm32::Timer<timer_hw(Id), Config>;

}  // namespace rtos::port::stm32f4

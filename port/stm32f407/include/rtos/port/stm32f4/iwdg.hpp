// SPDX-License-Identifier: MIT
//
// STM32F407 independent watchdog: the shared driver (stm32/iwdg.hpp, RM0090 Rev 22 chapter 21)
// with the F407's LSI bounds (DS8626 Table 35: 17..47 kHz):
//
//   using Watchdog = Iwdg<{.pclk1_hz = clocks.pclk1_hz(), .timeout_ms = 2000}>;
//   Watchdog::start();  ...  Watchdog::kick();
//
// 2 s therefore means: no reset before 2 s (LSI 47 kHz), at the latest after about 5.5 s (17 kHz).
#pragma once

#include <cstdint>

#include "rtos/port/stm32/iwdg.hpp"
#include "rtos/port/stm32f4/chip.hpp"

namespace rtos::port::stm32f4 {

using stm32::IwdgConfig, stm32::IwdgRegisters;

inline constexpr stm32::IwdgHw iwdg_hw{.base = periph_base + 0x0000'3000, .lsi_min_hz = lsi_min_hz,
                                       .lsi_max_hz = lsi_max_hz};

/// Prescaler and reload for `timeout_ms` at the F407's LSI bounds.
[[nodiscard]] constexpr IwdgRegisters iwdg_registers(std::uint32_t timeout_ms) noexcept {
    return stm32::iwdg_registers(timeout_ms, lsi_min_hz, lsi_max_hz);
}

template <IwdgConfig Config>
using Iwdg = stm32::Iwdg<iwdg_hw, Config>;

}  // namespace rtos::port::stm32f4

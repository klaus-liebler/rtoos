// SPDX-License-Identifier: MIT
//
// STM32F103 independent watchdog: the shared driver (stm32/iwdg.hpp, RM0008 rev 21 chapter 19)
// with the F103's LSI bounds (DS5319: 30..60 kHz):
//
//   using Watchdog = Iwdg<{.pclk1_hz = clocks.pclk1_hz(), .timeout_ms = 2000}>;
//   Watchdog::start();  ...  Watchdog::kick();
//
// 2 s therefore means: no reset before 2 s (LSI 60 kHz), at the latest after 4 s (30 kHz).
#pragma once

#include <cstdint>

#include "rtos/port/stm32/iwdg.hpp"
#include "rtos/port/stm32f1/chip.hpp"

namespace rtos::port::stm32f1 {

using stm32::IwdgConfig, stm32::IwdgRegisters;

inline constexpr stm32::IwdgHw iwdg_hw{.base = periph_base + 0x0000'3000, .lsi_min_hz = lsi_min_hz,
                                       .lsi_max_hz = lsi_max_hz};

/// Prescaler and reload for `timeout_ms` at the F103's LSI bounds.
[[nodiscard]] constexpr IwdgRegisters iwdg_registers(std::uint32_t timeout_ms) noexcept {
    return stm32::iwdg_registers(timeout_ms, lsi_min_hz, lsi_max_hz);
}

template <IwdgConfig Config>
using Iwdg = stm32::Iwdg<iwdg_hw, Config>;

}  // namespace rtos::port::stm32f1

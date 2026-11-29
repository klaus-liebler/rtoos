// SPDX-License-Identifier: MIT
//
// STM32F407 bxCAN: the shared driver (stm32/bxcan.hpp, RM0090 Rev 22 chapter 32) on CAN1, which
// owns the filter banks (CAN2 shares them and is not supported):
//
//   using Can = BxCan<{.kernel_hz = clocks.pclk1_hz(), .cpu_hz = clocks.sysclk_hz(), .bitrate = 125'000}>;
#pragma once

#include "rtos/port/stm32/bxcan.hpp"
#include "rtos/port/stm32f4/chip.hpp"
#include "rtos/port/stm32f4/rcc.hpp"

namespace rtos::port::stm32f4 {

using stm32::CanFrame, stm32::CanStatus, stm32::CanBitTiming;
using stm32::BxCanConfig, stm32::bxcan_bit_timing, stm32::bxcan_btr;

inline constexpr stm32::BxCanHw can1_hw{.base = periph_base + 0x0000'6400,
                                        .gate = rcc::gate::can1,
                                        .irq_tx = static_cast<std::uint8_t>(Irq::CAN1_TX),
                                        .irq_rx0 = static_cast<std::uint8_t>(Irq::CAN1_RX0),
                                        .irq_rx1 = static_cast<std::uint8_t>(Irq::CAN1_RX1),
                                        .irq_sce = static_cast<std::uint8_t>(Irq::CAN1_SCE)};

template <BxCanConfig Config>
using BxCan = stm32::BxCan<can1_hw, Config>;

}  // namespace rtos::port::stm32f4

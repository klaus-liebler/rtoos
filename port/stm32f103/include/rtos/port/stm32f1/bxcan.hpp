// SPDX-License-Identifier: MIT
//
// STM32F103 bxCAN: the shared driver (stm32/bxcan.hpp, RM0008 rev 21 chapter 24) on the F103's
// CAN1 (14 filter banks; shares 512 bytes of SRAM with the USB device):
//
//   using Can = BxCan<{.kernel_hz = clocks.pclk1_hz(), .cpu_hz = clocks.sysclk_hz(), .bitrate = 125'000}>;
#pragma once

#include "rtos/port/stm32/bxcan.hpp"
#include "rtos/port/stm32f1/chip.hpp"
#include "rtos/port/stm32f1/rcc.hpp"

namespace rtos::port::stm32f1 {

using stm32::CanFrame, stm32::CanStatus, stm32::CanBitTiming;
using stm32::BxCanConfig, stm32::bxcan_bit_timing, stm32::bxcan_btr;

inline constexpr stm32::BxCanHw can1_hw{.base = periph_base + 0x0000'6400,
                                        .gate = rcc::gate::can1,
                                        .irq_tx = static_cast<std::uint8_t>(Irq::USB_HP_CAN1_TX),
                                        .irq_rx0 = static_cast<std::uint8_t>(Irq::USB_LP_CAN1_RX0),
                                        .irq_rx1 = static_cast<std::uint8_t>(Irq::CAN1_RX1),
                                        .irq_sce = static_cast<std::uint8_t>(Irq::CAN1_SCE)};

template <BxCanConfig Config>
using BxCan = stm32::BxCan<can1_hw, Config>;

}  // namespace rtos::port::stm32f1

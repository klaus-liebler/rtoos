// SPDX-License-Identifier: MIT
//
// STM32F103 USART: the first-generation driver (stm32/usart_v1.hpp, RM0008 rev 21 chapter 27)
// with the F103's instances:
//
//   Usart<UsartId::Usart1>           polled put/write/flush (console, fault handlers)
//   BufferedUart<UsartId::Usart1, C> interrupt driven: receive and transmit rings
//
//   constexpr UartConfig console{.kernel_hz = clocks.pclk2_hz(), .baud = 115'200};
//   Usart<UsartId::Usart1>::configure<console>();
//
// Kernel clock: PCLK2 for USART1, PCLK1 for USART2/3.
#pragma once

#include <cstddef>
#include <cstdint>

#include "rtos/port/stm32/usart_v1.hpp"
#include "rtos/port/stm32f1/chip.hpp"
#include "rtos/port/stm32f1/rcc.hpp"

namespace rtos::port::stm32f1 {

using stm32::Parity, stm32::UartStats, stm32::uart_brr;
using stm32::v1::UartConfig, stm32::v1::UartRegisters, stm32::v1::UsartHw;
using stm32::v1::uart_baud_error, stm32::v1::uart_registers, stm32::v1::checked_uart_registers;

enum class UsartId : std::uint8_t { Usart1, Usart2, Usart3 };

[[nodiscard]] consteval UsartHw usart_hw(UsartId id) {
    switch (id) {
        case UsartId::Usart1: return {periph_base + 0x0001'3800, rcc::gate::usart1, 37};
        case UsartId::Usart2: return {periph_base + 0x0000'4400, rcc::gate::usart2, 38};
        case UsartId::Usart3: return {periph_base + 0x0000'4800, rcc::gate::usart3, 39};
    }
    return {};
}

template <UsartId Id>
using Usart = stm32::v1::Usart<usart_hw(Id)>;

template <UsartId Id, UartConfig Config, std::size_t RxBytes = 128, std::size_t TxBytes = 256>
using BufferedUart = stm32::v1::BufferedUart<usart_hw(Id), Config, RxBytes, TxBytes>;

}  // namespace rtos::port::stm32f1

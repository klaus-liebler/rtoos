// SPDX-License-Identifier: MIT
//
// Self-test, the STM32F407 part: kernel binding, clock and console, interrupt vectors, fault
// handlers. The drivers are covered by the host tests and drivers_check.
#include <array>
#include <cstdint>

#include "rtos/port/cm4/port.hpp"
#include "rtos/port/stm32f4/gpio.hpp"
#include "rtos/port/stm32f4/usart.hpp"
#include "selftest.hpp"

RTOS_CM4_BIND_KERNEL(kernel)

namespace {
namespace f4 = rtos::port::stm32f4;
using Console = f4::Usart<f4::UsartId::Usart1>;
using f4::gpio::GpioPort, f4::gpio::Signal;

constexpr std::array console_pins{
    f4::gpio::alternate({GpioPort::A, 9}, Signal::USART1_TX),
    f4::gpio::alternate({GpioPort::A, 10}, Signal::USART1_RX, f4::gpio::Speed::Low, f4::gpio::Pull::Up),
};
}  // namespace

namespace target {

void init() noexcept {
    (void)f4::rcc::configure_clocks<clocks>();  // HSI only: cannot fail
    f4::gpio::configure<console_pins>();
    Console::configure<f4::UartConfig{.kernel_hz = clocks.pclk2_hz(), .baud = 115'200}>();
}

void print(std::string_view text) noexcept { Console::write(text); }

void print_dec(std::uint32_t value) noexcept {
    std::array<char, 10> digits{};
    std::size_t n = 0;
    do {
        digits[n++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    while (n != 0) {
        Console::put(digits[--n]);
    }
}

void print_hex(std::uint32_t value) noexcept {
    Console::write("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        Console::put("0123456789ABCDEF"[(value >> shift) & 0xFu]);
    }
}

void flush() noexcept { Console::flush(); }

}  // namespace target

void selftest::target_tests() {}

extern "C" {
void TIM2_IRQHandler() noexcept { selftest::spare_irq(0); }
void TIM3_IRQHandler() noexcept { selftest::spare_irq(1); }
void TIM4_IRQHandler() noexcept { selftest::spare_irq(2); }
void TIM5_IRQHandler() noexcept { selftest::spare_irq(3); }

void UsageFault_Handler() noexcept { selftest::fatal("UsageFault"); }
void HardFault_Handler() noexcept { selftest::fatal("HardFault"); }
void MemManage_Handler() noexcept { selftest::fatal("MemManage"); }
void BusFault_Handler() noexcept { selftest::fatal("BusFault"); }
}

// SPDX-License-Identifier: MIT
//
// STM32F407 I2C controller: the first-generation driver (stm32/i2c_v1.hpp, RM0090 Rev 22 chapter
// 27) with the F407's instances (addresses, IRQs: SVD STM32F407.svd), its FREQ limit (50 MHz,
// RM0090 27.6.2; PCLK1 is at most 42 MHz) and its GPIO for the bus recovery (GPIOx_MODER):
//
//   using Bus = I2cMaster<I2cId::I2c1, {.pclk1_hz = clocks.pclk1_hz(), .cpu_hz = clocks.sysclk_hz(),
//                                       .bus_hz = 50'000, .scl = {GpioPort::B, 8}, .sda = {GpioPort::B, 9}}>;
//   Bus::init();
//
// ES0182 2.10.1 "Spurious bus error detection in controller mode": BERR is cleared, the transfer
// goes on (I2cHw::berr_is_spurious). The other errata: stm32/i2c_v1.hpp.
#pragma once

#include <cstdint>

#include "rtos/port/stm32/i2c_v1.hpp"
#include "rtos/port/stm32f4/chip.hpp"
#include "rtos/port/stm32f4/gpio.hpp"
#include "rtos/port/stm32f4/rcc.hpp"

namespace rtos::port::stm32f4 {

using stm32::I2cResult;
using stm32::v1::I2cConfig, stm32::v1::I2cStats, stm32::v1::I2cTiming;

enum class I2cId : std::uint8_t { I2c1, I2c2, I2c3 };

/// FREQ, CCR, TRISE for the F407 (FREQ up to 50 MHz, RM0090 27.6.2).
[[nodiscard]] constexpr I2cTiming i2c_timing(std::uint32_t pclk1_hz, std::uint32_t bus_hz) noexcept {
    return stm32::v1::i2c_timing(pclk1_hz, bus_hz, 50);
}

namespace i2c_f4_detail {
struct I2cPins {
    gpio::Signal scl, sda;
};

[[nodiscard]] consteval stm32::v1::I2cHw i2c_hw(I2cId id) {
    switch (id) {
        case I2cId::I2c1: return {periph_base + 0x0000'5400, rcc::gate::i2c1, 31, 32, 50, true};
        case I2cId::I2c2: return {periph_base + 0x0000'5800, rcc::gate::i2c2, 33, 34, 50, true};
        case I2cId::I2c3: return {periph_base + 0x0000'5C00, rcc::gate::i2c3, 72, 73, 50, true};
    }
    return {};
}

[[nodiscard]] consteval I2cPins i2c_pins(I2cId id) {
    switch (id) {
        case I2cId::I2c1: return {gpio::Signal::I2C1_SCL, gpio::Signal::I2C1_SDA};
        case I2cId::I2c2: return {gpio::Signal::I2C2_SCL, gpio::Signal::I2C2_SDA};
        case I2cId::I2c3: return {gpio::Signal::I2C3_SCL, gpio::Signal::I2C3_SDA};
    }
    return {};
}

/// The bus recovery's GPIO on the F4: GPIOx_MODER output (01) while SCL/SDA are clocked by hand;
/// OTYPER keeps open drain (the I2C pins are configured open drain), then back to alternate.
struct RecoveryPins {
    static constexpr std::uint32_t moder_output = 0b01;
    static std::uint32_t save(gpio::Pin pin) noexcept { return gpio::mode_of(pin); }
    static void to_open_drain_output(gpio::Pin pin) noexcept { gpio::set_mode(pin, moder_output); }
    static void restore(gpio::Pin pin, std::uint32_t saved) noexcept { gpio::set_mode(pin, saved); }
    static void write(gpio::Pin pin, bool high) noexcept { gpio::write(pin, high); }
    static bool read(gpio::Pin pin) noexcept { return gpio::read(pin); }
};
}  // namespace i2c_f4_detail

template <I2cId Id, I2cConfig Config>
class I2cMaster
    : public stm32::v1::I2cMaster<i2c_f4_detail::i2c_hw(Id), Config, i2c_f4_detail::RecoveryPins> {
    static constexpr i2c_f4_detail::I2cPins signals = i2c_f4_detail::i2c_pins(Id);
    static_assert(gpio::function_af(Config.scl, signals.scl) >= 0, "the SCL pin does not carry this I2C's SCL");
    static_assert(gpio::function_af(Config.sda, signals.sda) >= 0, "the SDA pin does not carry this I2C's SDA");
};

}  // namespace rtos::port::stm32f4

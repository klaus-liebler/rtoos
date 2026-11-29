// SPDX-License-Identifier: MIT
//
// STM32F103 I2C controller: the first-generation driver (stm32/i2c_v1.hpp, RM0008 rev 21 chapter
// 26) with the F103's instances, its FREQ limit (36 MHz) and its GPIO for the bus recovery
// (CRL/CRH nibbles):
//
//   using Bus = I2cMaster<I2cId::I2c2, {.pclk1_hz = clocks.pclk1_hz(), .cpu_hz = clocks.sysclk_hz(),
//                                       .bus_hz = 50'000, .scl = {GpioPort::B, 10}, .sda = {GpioPort::B, 11}}>;
//   Bus::init();
//   if (Bus::write_register(0x40, 0x06, data) != I2cResult::Ok) { Bus::recover(); }
//
// The SCL/SDA pins are part of the configuration and must carry this instance's signals (pin
// database), because the bus recovery drives them as GPIOs. The F103 errata the driver handles
// (ES096 2.8.x) are listed in stm32/i2c_v1.hpp.
#pragma once

#include <cstdint>

#include "rtos/port/stm32/i2c_v1.hpp"
#include "rtos/port/stm32f1/chip.hpp"
#include "rtos/port/stm32f1/gpio.hpp"
#include "rtos/port/stm32f1/rcc.hpp"

namespace rtos::port::stm32f1 {

using stm32::I2cResult;
using stm32::v1::I2cConfig, stm32::v1::I2cStats, stm32::v1::I2cTiming;

enum class I2cId : std::uint8_t { I2c1, I2c2 };

/// FREQ, CCR, TRISE for the F103 (FREQ up to 36 MHz, RM0008 26.6.2).
[[nodiscard]] constexpr I2cTiming i2c_timing(std::uint32_t pclk1_hz, std::uint32_t bus_hz) noexcept {
    return stm32::v1::i2c_timing(pclk1_hz, bus_hz, 36);
}

namespace i2c_f1_detail {
struct I2cPins {
    gpio::Signal scl, sda;
};

[[nodiscard]] consteval stm32::v1::I2cHw i2c_hw(I2cId id) {
    switch (id) {
        case I2cId::I2c1: return {periph_base + 0x0000'5400, rcc::gate::i2c1, 31, 32, 36, false};
        case I2cId::I2c2: return {periph_base + 0x0000'5800, rcc::gate::i2c2, 33, 34, 36, false};
    }
    return {};
}

[[nodiscard]] consteval I2cPins i2c_pins(I2cId id) {
    switch (id) {
        case I2cId::I2c1: return {gpio::Signal::I2C1_SCL, gpio::Signal::I2C1_SDA};
        case I2cId::I2c2: return {gpio::Signal::I2C2_SCL, gpio::Signal::I2C2_SDA};
    }
    return {};
}

/// The bus recovery's GPIO on the F1: the pin's CRL/CRH nibble, GPIO output open-drain 2 MHz
/// (CNF 01, MODE 10) while SCL/SDA are clocked by hand (RM0008 9.2.1).
struct RecoveryPins {
    static constexpr std::uint32_t nibble_gpio_od = 0b0110;
    static std::uint32_t save(gpio::Pin pin) noexcept {
        const auto& r = *reinterpret_cast<volatile std::uint32_t*>(gpio::gpio_base + 0x400u * static_cast<unsigned>(pin.port) +
                                                                     (pin.number < 8 ? 0x00 : 0x04));
        return (r >> (4 * (pin.number % 8))) & 0xFu;
    }
    static void to_open_drain_output(gpio::Pin pin) noexcept { gpio::set_nibble(pin, nibble_gpio_od); }
    static void restore(gpio::Pin pin, std::uint32_t saved) noexcept { gpio::set_nibble(pin, saved); }
    static void write(gpio::Pin pin, bool high) noexcept { gpio::write(pin, high); }
    static bool read(gpio::Pin pin) noexcept { return gpio::read(pin); }
};
}  // namespace i2c_f1_detail

template <I2cId Id, I2cConfig Config>
class I2cMaster
    : public stm32::v1::I2cMaster<i2c_f1_detail::i2c_hw(Id), Config, i2c_f1_detail::RecoveryPins> {
    static constexpr i2c_f1_detail::I2cPins signals = i2c_f1_detail::i2c_pins(Id);
    static_assert(gpio::detail::find(Config.scl, signals.scl) != nullptr, "the SCL pin does not carry this I2C's SCL");
    static_assert(gpio::detail::find(Config.sda, signals.sda) != nullptr, "the SDA pin does not carry this I2C's SDA");
};

}  // namespace rtos::port::stm32f1

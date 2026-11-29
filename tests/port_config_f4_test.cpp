// SPDX-License-Identifier: MIT
//
// Compile-time configuration of the STM32F407 chip drivers: the register values the drivers write
// are computed here exactly as on the target (they are constexpr), so their limits can be checked
// against RM0090 Rev 22, the STM32CubeMX database and the datasheet DS8626 Rev 12 on the host.
// Expected encodings: RM0090 (RCC_PLLCFGR, RCC_CFGR, FLASH_ACR, I2C_CCR/TRISE, USART_BRR, CAN_BTR,
// IWDG), SVD STM32F407.svd (addresses, IRQs), CubeMX pin database (alternate functions).
#include <gtest/gtest.h>

#include <array>

#include "rtos/port/stm32f4/bxcan.hpp"
#include "rtos/port/stm32f4/chip.hpp"
#include "rtos/port/stm32f4/clocks.hpp"
#include "rtos/port/stm32f4/gpio.hpp"
#include "rtos/port/stm32f4/i2c.hpp"
#include "rtos/port/stm32f4/iwdg.hpp"
#include "rtos/port/stm32f4/usart.hpp"

namespace {

namespace f4 = rtos::port::stm32f4;
using f4::gpio::GpioPort, f4::gpio::Signal;

TEST(F4Clocks, HseCrystalTo168MHz) {
    // the sensact HS08 board: 8 MHz crystal / 4 = 2 MHz, x 168 = 336 MHz, / 2 = 168 MHz, / 7 = 48 MHz
    constexpr f4::rcc::ClockTree t{.pll_source = f4::rcc::PllSource::Hse, .hse_hz = 8'000'000, .pll_m = 4,
                                   .pll_n = 168, .pll_p = 2, .pll_q = 7};
    static_assert(t.valid());
    EXPECT_EQ(t.vco_input_hz(), 2'000'000u);
    EXPECT_EQ(t.vco_hz(), 336'000'000u);
    EXPECT_EQ(t.sysclk_hz(), 168'000'000u);
    EXPECT_EQ(t.pll48_hz(), 48'000'000u);
    EXPECT_EQ(t.pclk1_hz(), 42'000'000u);
    EXPECT_EQ(t.pclk2_hz(), 84'000'000u);
    EXPECT_EQ(t.timer1_hz(), 84'000'000u) << "APB1 divided: timers at 2 x PCLK1";
    EXPECT_EQ(t.timer2_hz(), 168'000'000u);
    EXPECT_EQ(t.wait_states(), 5u) << "RM0090 Table 11, 2.7..3.6 V: 150 < HCLK <= 168 MHz";
    // PLLCFGR: M 5:0, N 14:6, P 17:16 = (2/2 - 1) = 0, PLLSRC 22, Q 27:24
    EXPECT_EQ(t.pllcfgr(), 4u | (168u << 6) | (0u << 16) | (1u << 22) | (7u << 24));
    // CFGR: HPRE /1 = 0, PPRE1 /4 = 101b at 12:10, PPRE2 /2 = 100b at 15:13
    EXPECT_EQ(t.cfgr(), (5u << 10) | (4u << 13));
}

TEST(F4Clocks, HsiPll) {
    // the self-test: HSI 16 MHz / 8 = 2 MHz x 168 = 336 MHz, / 2 = 168 MHz
    constexpr f4::rcc::ClockTree t{.pll_m = 8, .pll_n = 168, .pll_p = 2, .pll_q = 7};
    static_assert(t.valid());
    EXPECT_FALSE(t.uses_hse());
    EXPECT_EQ(t.sysclk_hz(), 168'000'000u);
    EXPECT_EQ(t.pllcfgr() & (1u << 22), 0u) << "PLLSRC = HSI";
}

TEST(F4Clocks, Limits) {
    constexpr f4::rcc::ClockTree ok{.pll_source = f4::rcc::PllSource::Hse, .hse_hz = 8'000'000, .pll_m = 4,
                                    .pll_n = 168, .pll_p = 2, .pll_q = 7};
    auto with = [&](auto change) {
        f4::rcc::ClockTree t = ok;
        change(t);
        return t.valid();
    };
    EXPECT_TRUE(with([](auto& t) { t.pll_m = 8; t.pll_n = 336; })) << "VCO input 1 MHz x 336: the same 168 MHz";
    EXPECT_FALSE(with([](auto& t) { t.pll_m = 2; })) << "VCO input 4 MHz > 2 MHz (RM0090)";
    EXPECT_FALSE(with([](auto& t) { t.pll_m = 3; })) << "8 MHz / 3 not whole";
    EXPECT_FALSE(with([](auto& t) { t.pll_n = 180; })) << "SYSCLK 180 MHz > 168 MHz";
    EXPECT_FALSE(with([](auto& t) { t.pll_n = 40; })) << "PLLN < 50";
    EXPECT_FALSE(with([](auto& t) { t.pll_p = 3; })) << "PLLP only 2, 4, 6, 8";
    EXPECT_FALSE(with([](auto& t) { t.pll_q = 6; })) << "48 MHz domain 56 MHz > 48 MHz";
    EXPECT_FALSE(with([](auto& t) { t.apb1_div = 2; })) << "PCLK1 84 MHz > 42 MHz";
    EXPECT_FALSE(with([](auto& t) { t.apb2_div = 1; })) << "PCLK2 168 MHz > 84 MHz";
    EXPECT_FALSE(with([](auto& t) { t.hse_hz = 30'000'000; t.pll_m = 15; })) << "crystal above 26 MHz";
    EXPECT_TRUE(with([](auto& t) { t.hse_hz = 30'000'000; t.hse_bypass = true; t.pll_m = 15; }))
        << "external clock up to 50 MHz";
}

TEST(F4Flash, WaitStatesPer30MHz) {
    // RM0090 Table 11 at 2.7 .. 3.6 V
    EXPECT_EQ(f4::flash::wait_states(16'000'000), 0u);
    EXPECT_EQ(f4::flash::wait_states(30'000'000), 0u);
    EXPECT_EQ(f4::flash::wait_states(30'000'001), 1u);
    EXPECT_EQ(f4::flash::wait_states(60'000'000), 1u);
    EXPECT_EQ(f4::flash::wait_states(90'000'000), 2u);
    EXPECT_EQ(f4::flash::wait_states(120'000'000), 3u);
    EXPECT_EQ(f4::flash::wait_states(150'000'000), 4u);
    EXPECT_EQ(f4::flash::wait_states(168'000'000), 5u);
}

TEST(F4Flash, SectorLayoutOfTheXE) {
    // RM0090 Table 5
    EXPECT_EQ(f4::flash_sector_start(0), 0x0800'0000u);
    EXPECT_EQ(f4::flash_sector_start(1), 0x0800'4000u);
    EXPECT_EQ(f4::flash_sector_start(4), 0x0801'0000u);
    EXPECT_EQ(f4::flash_sector_start(5), 0x0802'0000u);
    EXPECT_EQ(f4::flash_sector_start(7), 0x0806'0000u);
    EXPECT_EQ(f4::flash_sector_bytes(3), 16u * 1024);
    EXPECT_EQ(f4::flash_sector_bytes(4), 64u * 1024);
    EXPECT_EQ(f4::flash_sector_bytes(7), 128u * 1024);
    EXPECT_EQ(f4::flash_sector_start(f4::flash_sector_count - 1) + f4::flash_sector_bytes(f4::flash_sector_count - 1),
              f4::flash_base + f4::flash_bytes);
}

TEST(F4I2c, FrequencyUpTo50MHz) {
    // PCLK1 42 MHz: FREQ 42 (the F1 rejects anything above 36)
    constexpr f4::I2cTiming slow = f4::i2c_timing(42'000'000, 50'000);
    ASSERT_TRUE(slow.valid);
    EXPECT_EQ(slow.freq, 42u);
    EXPECT_EQ(slow.ccr, 420u);  // 42 MHz / (2 x 50 kHz)
    EXPECT_EQ(slow.trise, 43u);
    EXPECT_FALSE(rtos::port::stm32::v1::i2c_timing(42'000'000, 50'000, 36).valid) << "the F1 limit";
    constexpr f4::I2cTiming fast = f4::i2c_timing(42'000'000, 400'000);
    ASSERT_TRUE(fast.valid);
    EXPECT_EQ(fast.ccr, (1u << 15) | 35u);  // 42 MHz / (3 x 400 kHz) = 35
    EXPECT_FALSE(f4::i2c_timing(51'000'000, 50'000).valid) << "FREQ above 50 MHz";
}

TEST(F4Usart, BaudRateRegisterAt84MHz) {
    constexpr f4::UartConfig c{.kernel_hz = 84'000'000, .baud = 115'200};
    EXPECT_EQ(f4::uart_registers(c).brr, 729u);  // 84e6 / 115200 = 729.17 -> mantissa 45, fraction 9
    EXPECT_LE(f4::uart_baud_error(c), 20u);
}

TEST(F4BxCan, BitTimingAt42MHz) {
    constexpr auto t = f4::bxcan_bit_timing(42'000'000, 125'000, 875);
    ASSERT_TRUE(t.valid);
    EXPECT_EQ(t.prescaler * t.quanta(), 336u);  // 42 MHz / 125 kbit/s
    EXPECT_GE(t.sample_permille() + 50, 875u);
    EXPECT_LE(t.sample_permille(), 875u + 50);
}

TEST(F4Iwdg, TimeoutNeverEarlierThanAskedAt47kHz) {
    // DS8626 Table 35: LSI 17 .. 47 kHz
    constexpr f4::IwdgRegisters r = f4::iwdg_registers(2'000);
    ASSERT_TRUE(r.valid);
    EXPECT_GE(r.earliest_ms(), 2'000u);
    EXPECT_LE(r.earliest_ms(), 2'010u);
    EXPECT_LE(r.latest_ms(), 5'600u);  // at 17 kHz
    EXPECT_FALSE(f4::iwdg_registers(30'000).valid) << "above 4096 x 256 / 47 kHz = 22 s";
}

TEST(F4Gpio, PinDatabase) {
    // the sensact HS08 board: CAN1 on PD0/PD1, I2C1 on PB8/PB9, I2C3 on PA8/PC9, USART1 on PA9/PA10
    static_assert(f4::gpio::function_af({GpioPort::D, 0}, Signal::CAN1_RX) == 9);
    static_assert(f4::gpio::function_af({GpioPort::D, 1}, Signal::CAN1_TX) == 9);
    static_assert(f4::gpio::function_af({GpioPort::B, 8}, Signal::I2C1_SCL) == 4);
    static_assert(f4::gpio::function_af({GpioPort::C, 9}, Signal::I2C3_SDA) == 4);
    static_assert(f4::gpio::function_af({GpioPort::A, 9}, Signal::USART1_TX) == 7);
    static_assert(f4::gpio::function_af({GpioPort::A, 9}, Signal::CAN1_TX) == -1);
    constexpr std::array pins{f4::gpio::alternate({GpioPort::D, 1}, Signal::CAN1_TX),
                              f4::gpio::alternate({GpioPort::B, 8}, Signal::I2C1_SCL, f4::gpio::Speed::Low,
                                                  f4::gpio::Pull::None, true)};
    constexpr auto plans = f4::gpio::plan(pins);
    EXPECT_EQ(plans[3].mode & (3u << 2), 2u << 2) << "PD1 alternate";
    EXPECT_EQ(plans[3].afl & (0xFu << 4), 9u << 4) << "PD1 AF9";
    EXPECT_EQ(plans[1].type & (1u << 8), 1u << 8) << "PB8 open drain";
    EXPECT_EQ(plans[1].afh & 0xFu, 4u) << "PB8 AF4";
}

}  // namespace

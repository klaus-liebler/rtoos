// SPDX-License-Identifier: MIT
//
// STM32F407xE/xG chip constants. Addresses and IRQ numbers: ST's SVD (STM32F407.svd from
// STM32CubeProgrammer), memory map and flash organization: RM0090 Rev 22 (Table 5, chapter 2),
// oscillator limits: datasheet DS8626 Rev 12.
#pragma once

#include <cstddef>
#include <cstdint>

#include "rtos/port/cortex_m/registers.hpp"

namespace rtos::port::stm32f4 {

/// Peripheral register at `periph_base + offset` (APB1 0x4000'0000, APB2 0x4001'0000,
/// AHB1 0x4002'0000).
inline constexpr std::uintptr_t periph_base = 0x4000'0000;
template <std::uintptr_t Offset>
using PReg = cortex_m::Reg<periph_base + Offset>;

inline constexpr std::uint32_t hsi_hz = 16'000'000;  // RM0090 6.2.2
/// LSI: 17..47 kHz, typically 32 kHz (DS8626 Table 35, "evaluated by characterization").
inline constexpr std::uint32_t lsi_min_hz = 17'000, lsi_typ_hz = 32'000, lsi_max_hz = 47'000;

inline constexpr std::uintptr_t flash_base = 0x0800'0000;
/// STM32F407xE: 512 KB (sectors 0..7); the xG has 1 MB (sectors 0..11). RM0090 Table 5.
inline constexpr std::size_t flash_bytes = 512 * 1024;
inline constexpr std::uintptr_t sram_base = 0x2000'0000;
inline constexpr std::size_t sram_bytes = 128 * 1024;    // SRAM1 112 KB + SRAM2 16 KB, contiguous
inline constexpr std::uintptr_t ccm_base = 0x1000'0000;
inline constexpr std::size_t ccm_bytes = 64 * 1024;      // CPU only: no DMA
/// 96-bit unique device ID and the flash size in KB (RM0090 39.1/39.2).
inline constexpr std::uintptr_t uid_base = 0x1FFF'7A10;
inline constexpr std::uintptr_t flash_size_kb_address = 0x1FFF'7A22;

/// Flash sectors of the main memory (RM0090 Table 5): 4 x 16 KB, 64 KB, then 128 KB each.
[[nodiscard]] constexpr std::uintptr_t flash_sector_start(unsigned sector) noexcept {
    if (sector < 4) return flash_base + sector * 0x4000u;
    if (sector == 4) return flash_base + 0x1'0000u;
    return flash_base + 0x2'0000u + (sector - 5) * 0x2'0000u;
}
[[nodiscard]] constexpr std::size_t flash_sector_bytes(unsigned sector) noexcept {
    return sector < 4 ? 0x4000u : (sector == 4 ? 0x1'0000u : 0x2'0000u);
}
inline constexpr unsigned flash_sector_count = 8;  // xE

/// NVIC interrupt numbers used by drivers and boards (full list: vectors.cpp). The NVIC
/// implements 4 priority bits.
enum class Irq : std::uint8_t {
    FLASH = 4,
    EXTI0 = 6,
    EXTI1 = 7,
    CAN1_TX = 19,
    CAN1_RX0 = 20,
    CAN1_RX1 = 21,
    CAN1_SCE = 22,
    TIM2 = 28,
    TIM3 = 29,
    TIM4 = 30,
    I2C1_EV = 31,
    I2C1_ER = 32,
    I2C2_EV = 33,
    I2C2_ER = 34,
    USART1 = 37,
    USART2 = 38,
    USART3 = 39,
    TIM5 = 50,
    USART6 = 71,
    I2C3_EV = 72,
    I2C3_ER = 73,
};

}  // namespace rtos::port::stm32f4

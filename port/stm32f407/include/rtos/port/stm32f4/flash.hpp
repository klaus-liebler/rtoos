// SPDX-License-Identifier: MIT
//
// STM32F407 flash interface: access control - wait states, prefetch, instruction and data cache
// (RM0090 Rev 22, 3.5 "Read interface"; FLASH_ACR bits: ST's SVD STM32F407.svd).
#pragma once

#include <cstdint>

#include "rtos/port/stm32f4/chip.hpp"

namespace rtos::port::stm32f4::flash {

using ACR = PReg<0x0002'3C00 + 0x00>;  // reset 0: no wait state, prefetch and caches off

inline constexpr std::uint32_t acr_latency_msk = 7u << 0, acr_prften = 1u << 8, acr_icen = 1u << 9,
                               acr_dcen = 1u << 10;

/// Wait states for HCLK at VDD 2.7 .. 3.6 V (RM0090 Table 11): one per started 30 MHz -
/// 0 up to 30 MHz, 1 up to 60 MHz, ..., 5 up to 168 MHz.
[[nodiscard]] constexpr std::uint32_t wait_states(std::uint32_t hclk_hz) noexcept {
    return hclk_hz <= 30'000'000 ? 0 : (hclk_hz - 1) / 30'000'000;
}

/// Wait states with prefetch and both caches on (the ART accelerator; RM0090 3.5.2). Set before
/// raising, after lowering HCLK.
inline void set_latency(std::uint32_t wait_states) noexcept {
    ACR::write((ACR::read() & ~acr_latency_msk) | acr_prften | acr_icen | acr_dcen | wait_states);
    while ((ACR::read() & acr_latency_msk) != wait_states) {
    }
}

}  // namespace rtos::port::stm32f4::flash

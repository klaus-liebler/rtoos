// SPDX-License-Identifier: MIT
//
// STM32H743 start-up hook (port/cortex_m/src/startup.cpp): the clocks of the D2 SRAMs.
//
// SRAM1-3 (0x3000'0000, D2 domain) hold .dma_buffer: the Ethernet descriptors and packet buffers,
// USB and other DMA buffers. Their clocks are off after reset (RCC_AHB2ENR.SRAM1EN/SRAM2EN/SRAM3EN,
// bits 29..31, reset value 0; RM0433, ST's SVD v2.4 of the STM32H743). Without them the CPU's
// writes there are lost: the start-up's zeroing and the constructors had no effect, the packet
// pool held what the SRAM contained after power-on, and the first received frame ended in a bus
// fault (NUCLEO-H743ZI, 2026-11-30). The emulators do not model these clock gates.
#include <cstdint>

extern "C" void rtos_chip_early_init() noexcept {
    constexpr std::uintptr_t rcc_ahb2enr = 0x5802'4400 + 0xDC;
    constexpr std::uint32_t sram1en = 1u << 29, sram2en = 1u << 30, sram3en = 1u << 31;
    auto& ahb2enr = *reinterpret_cast<volatile std::uint32_t*>(rcc_ahb2enr);
    ahb2enr = ahb2enr | sram1en | sram2en | sram3en;
    [[maybe_unused]] const std::uint32_t readback = ahb2enr;  // clocks on before the first access (ST HAL)
    __asm volatile("dsb" ::: "memory");
}

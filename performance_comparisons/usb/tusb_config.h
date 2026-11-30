/* SPDX-License-Identifier: MIT
 * TinyUSB configuration of the USB comparison: a CDC-ACM device on the board's full-speed
 * controller - STM32H743 USB2_OTG_FS (TinyUSB's dwc2 driver, root port 1) or STM32H563 USB_DRD_FS
 * (stm32_fsdev, port 0), chosen by CMake - no OS, 512-byte receive and transmit FIFOs like
 * rto5s' CdcAcm<> defaults. */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_MCU              PERFCMP_TUSB_MCU
#define CFG_TUSB_OS               OPT_OS_NONE
#define CFG_TUSB_DEBUG            0
#define CFG_TUD_ENABLED           1
#define CFG_TUD_MAX_SPEED         OPT_MODE_FULL_SPEED
#define BOARD_TUD_RHPORT          PERFCMP_TUSB_RHPORT
#define CFG_TUD_ENDPOINT0_SIZE    64
#define CFG_TUSB_MEM_ALIGN        __attribute__((aligned(4)))

#define CFG_TUD_CDC               1
#define CFG_TUD_MSC               0
#define CFG_TUD_HID               0
#define CFG_TUD_MIDI              0
#define CFG_TUD_VENDOR            0
#define CFG_TUD_CDC_RX_BUFSIZE    512
#define CFG_TUD_CDC_TX_BUFSIZE    512
#define CFG_TUD_CDC_EP_BUFSIZE    64

#endif

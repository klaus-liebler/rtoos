/* SPDX-License-Identifier: MIT
 *
 * USB device stack footprint, TinyUSB: the CDC-ACM echo device of apps/stm32h743/usb_echo.cpp
 * (perfcmp_usb_rtoos) on the same chip, compiler and flags. Same
 * descriptors: VID 0x1209, PID 0x0001, one CDC-ACM function, four strings. Polled from main(),
 * the USB interrupt calls tud_int_handler(). The console prints "SIZE RESULT: PASS" once the
 * stack is initialized (a size image: enumeration is not scripted for it).
 */
#include <string.h>

#include "tusb.h"

void perfcmp_print(const char* text);
void perfcmp_usb_clock(void);  /* board::init_usb(): HSI48 + CRS, kernel clock, VDDUSB */

void SVC_Handler(void) {}
void PendSV_Handler(void) {}
void SysTick_Handler(void) {}
void PERFCMP_USB_IRQ_HANDLER(void) { tud_int_handler(BOARD_TUD_RHPORT); }

/* ---- descriptors -------------------------------------------------------------------------- */

static const tusb_desc_device_t device_descriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x1209,
    .idProduct = 0x0001,
    .bcdDevice = 0x0100,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

const uint8_t* tud_descriptor_device_cb(void) { return (const uint8_t*)&device_descriptor; }

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
static const uint8_t configuration_descriptor[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(0, 4, 0x81, 8, 0x02, 0x82, 64),
};

const uint8_t* tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return configuration_descriptor;
}

static const char* const strings[] = {"rtoos", "FCU USB check", "0001", "rtoos echo"};
static uint16_t string_buffer[32];

const uint16_t* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    size_t n;
    if (index == 0) {
        string_buffer[1] = 0x0409;
        n = 1;
    } else {
        if (index > sizeof strings / sizeof strings[0]) {
            return NULL;
        }
        const char* s = strings[index - 1];
        n = strlen(s);
        if (n > 31) {
            n = 31;
        }
        for (size_t i = 0; i < n; ++i) {
            string_buffer[1 + i] = (uint16_t)s[i];
        }
    }
    string_buffer[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return string_buffer;
}

/* ---- echo --------------------------------------------------------------------------------- */

void perfcmp_tinyusb_main(void) {
    perfcmp_print("\nTinyUSB " TUSB_VERSION_STRING " CDC-ACM footprint (STM32H563 / Factory Control Unit)\n");
    perfcmp_usb_clock();
    const tusb_rhport_init_t init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL};
    tusb_rhport_init(BOARD_TUD_RHPORT, &init);
    perfcmp_print("SIZE RESULT: PASS\n");
    uint8_t buffer[128];
    for (;;) {
        tud_task();
        if (tud_cdc_available()) {
            const uint32_t n = tud_cdc_read(buffer, sizeof buffer);
            tud_cdc_write(buffer, n);
            tud_cdc_write_flush();
        }
    }
}

/*
 * usb_descriptors.c - USB descriptors: 2 CDC-ACM interfaces.
 *   ttyACM0 (Linux) / COMx: CM5 serial console (UART0, 1.5 Mbaud)
 *   ttyACM1 (Linux) / COMy: Pico command line ("help" command)
 * VID/PID: 0x2E8A (Raspberry Pi) / 0x0009 (generic "Pico SDK CDC", personal and
 * non-commercial use only; a product needs its own PID).
 */
#include "tusb.h"
#include "pico/unique_id.h"
#include <string.h>
#include "ui_text.h"

#define USB_VID 0x2E8A
#define USB_PID 0x0009
#define USB_BCD 0x0200

enum { ITF_CDC0 = 0, ITF_CDC0_DATA, ITF_CDC1, ITF_CDC1_DATA, ITF_TOTAL };

#define EPNUM_CDC0_NOTIF 0x81
#define EPNUM_CDC0_OUT   0x02
#define EPNUM_CDC0_IN    0x82
#define EPNUM_CDC1_NOTIF 0x83
#define EPNUM_CDC1_OUT   0x04
#define EPNUM_CDC1_IN    0x84

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = USB_BCD,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = USB_VID,
    .idProduct = USB_PID,
    .bcdDevice = 0x0100,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&desc_device; }

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + CFG_TUD_CDC * TUD_CDC_DESC_LEN)

static const uint8_t desc_config[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(ITF_CDC0, 4, EPNUM_CDC0_NOTIF, 8, EPNUM_CDC0_OUT, EPNUM_CDC0_IN, 64),
    TUD_CDC_DESCRIPTOR(ITF_CDC1, 5, EPNUM_CDC1_NOTIF, 8, EPNUM_CDC1_OUT, EPNUM_CDC1_IN, 64),
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return desc_config;
}

static char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
static const char *strings[] = {
    NULL,                            /* 0: language (handled separately) */
    "Ocellus",                /* 1: manufacturer */
    S_USB_PRODUCT,                    /* 2: product */
    serial,                          /* 3: serial number */
    S_USB_CDC0,                      /* 4: CDC0 */
    S_USB_CDC1,                      /* 5: CDC1 */
};

static uint16_t desc_str[40];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    uint8_t n;
    if (index == 0) {
        desc_str[1] = 0x0409;
        n = 1;
    } else {
        if (index >= sizeof(strings) / sizeof(strings[0])) return NULL;
        if (index == 3 && !serial[0]) pico_get_unique_board_id_string(serial, sizeof serial);
        const char *s = strings[index];
        n = (uint8_t)strlen(s);
        if (n > 39) n = 39;
        for (uint8_t i = 0; i < n; i++) desc_str[1 + i] = (uint8_t)s[i];
    }
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return desc_str;
}

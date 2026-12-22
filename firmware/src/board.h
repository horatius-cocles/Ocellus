/*
 * Ocellus - firmware of the Raspberry Pi Pico 2 (RP2350A)
 * board.h: the ONLY file to change if the wiring changes.
 *
 * Each PIN_xxx carries its schematic net name in square brackets: tools/check_pins.py compares
 * this file with hardware/main/netlist.csv and fails on any difference.
 * "GPx" = RP2350 GPIO number, not the physical pin number of the Pico.
 */
#pragma once

/* ---------------- CM5 power ---------------- */
#define PIN_PWR_EN           28  /* [PWR_EN] high = Q2 then Q1 conduct = 5 V on the CM5 */
#define PIN_RPIBOOT          15  /* [MASKROM_G] high = CM5 nRPIBOOT to ground (eMMC flashing) */
#define PIN_BTN_POWER        4   /* [BTN_POWER] front panel power button, active low */

/* ---------------- Link with the CM5 ---------------- */
#define PIN_CPU_UART_TX      0   /* [UART_PICO_TX] to CM5 GPIO15 */
#define PIN_CPU_UART_RX      1   /* [UART_PICO_RX] from CM5 GPIO14 */
#define CPU_UART             uart0
#define CPU_UART_BAUD_LINUX  1500000   /* Ocellus image */
#define CPU_UART_BAUD_RPIOS  115200    /* stock Raspberry Pi OS (test firmware) */

#define PIN_CPU_I2C_SDA      20  /* [I2C_CPU_SDA] I2C0 slave; pull-ups inside the CM5 */
#define PIN_CPU_I2C_SCL      21  /* [I2C_CPU_SCL] */
#define CPU_I2C              i2c0
#define CPU_I2C_ADDR         0x69

/* Interrupt to the CM5 (open drain). Its pull-up R8 (10 k) goes to the CM5's OWN 3.3 V:
 * released and read back, this line also tells whether the CM5 is powered. */
#define PIN_CPU_INT_N        22  /* [CPU_INT_N] */

#define PIN_CPU_SPI_RX       16  /* [SPI_RX_P] SPI0 slave, mode 3 */
#define PIN_CPU_SPI_CS       17  /* [SPI_CS_P] */
#define PIN_CPU_SPI_SCK      18  /* [SPI_SCK_P] */
#define PIN_CPU_FRAME_ACT_N  19  /* [FRAME_ACT_P] low = frame in progress */
#define CPU_SPI              spi0

/* ---------------- Waveshare 3.5" display (ST7796S) and touch (FT6336U) ---------------- */
#define PIN_LCD_DC           8   /* [LCD_DC] */
#define PIN_LCD_CS           9   /* [LCD_CS] */
#define PIN_LCD_SCK          10  /* [LCD_CLK] */
#define PIN_LCD_MOSI         11  /* [LCD_DIN] */
#define PIN_LCD_RST          12  /* [LCD_RST] also resets the touch controller */
#define PIN_LCD_BL           13  /* [LCD_BL] PWM6 B */
#define PIN_TOUCH_INT_N      26  /* [EXT_PIO0] */
#define LCD_SPI              spi1
/* 37.5 MHz actual. The ST7796S accepts 66 MHz for writes; 75 MHz (the Pico's next step) is above
 * the datasheet limit, even though Waveshare's example uses it. To be tried on the real cable. */
#define LCD_SPI_HZ           37500000
#define LCD_W                480
#define LCD_H                320

/* ---------------- I2C1 bus: front panel, touch, battery board ---------------- */
#define PIN_SENS_I2C_SDA     2   /* [I2C_SENS_SDA] */
#define PIN_SENS_I2C_SCL     3   /* [I2C_SENS_SCL] */
#define PIN_EXP_INT_N        5   /* [EXP_INT_N] expander only: the charger link J103 has no interrupt wire */
#define SENS_I2C             i2c1
#define SENS_I2C_HZ          400000
#define ADDR_EXPANDER        0x20 /* TCA9555PWR, U2 of the front panel */
#define ADDR_TOUCH           0x38
#define ADDR_CHARGER         0x6B /* datasheet value; polled every second through J103 */

/* 16-bit expander, wired as in hardware/front_panel/netlist.csv; button order in the
 * EXP_TO_REG table of expander.c. */
#define EXP_BUTTON_MASK      0x1FFF    /* P0.0 to P1.4: 13 buttons, 0 = pressed */
#define EXP_BIT_PWRBTN       13        /* P1.5, OUTPUT: high = CM5 PWR_Button pressed (Q4) */

/* ---------------- Front panel: haptic and LEDs ---------------- */
#define PIN_HAPTIC           6   /* [HAPTIC_G] high = motor on */
#define PIN_LED_DATA         7   /* [LED_DATA_3V] WS2812, PIO0 */
#define LED_COUNT            5   /* 4 "Link" driven by Linux + 1 "Power" */

/* ---------------- Expansion port ---------------- */
#define PIN_EXT_PWR_EN       14  /* [EXT_PWR_EN] high = 5 V and 3.3 V on J10 */
/* Fault of both TPS2553, low = overcurrent. Its pull-up R306 (10 k) goes to the 3.3 V derived from
 * the board 5 V: with the port off, this line also tells whether the board is powered. */
#define PIN_EXT_FAULT_N      27  /* [EXT_FAULT] */

/* ---------------- Internal to the Pico 2 ---------------- */
#define PIN_VSYS_ADC         29
#define VSYS_ADC_INPUT       3
#define PIN_PICO_LED         25

/* ---------------- Image sent by Linux (flipper-one-display driver) ---------------- */
#define CPU_FB_W             258   /* transmitted width */
#define CPU_FB_VISIBLE_W     256
#define CPU_FB_H             144
#define CPU_FB_SIZE          (CPU_FB_W * CPU_FB_H)

/* ---------------- Batteries: 2 x 21700 in series ----------------
 * The battery board's hardware cut-off is around 5.8 V; these thresholds sit above it. ASSUMPTIONS to tune. */
#define BATT_CELLS           2
#define BATT_MAH             5000  /* one 21700 cell, for the remaining time only */
#define CHARGE_MV_FULL       8400  /* never asks the charger for more than this */
#define BATT_MV_LOW          6400
#define BATT_MV_SHUTDOWN     6200
#define BATT_MV_CRITICAL     6000
#define BATT_LOW_SAMPLES     5     /* consecutive seconds before the clean shutdown */
#define BATT_CRIT_SAMPLES    30    /* consecutive seconds before the cut */

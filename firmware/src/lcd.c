/*
 * lcd.c - ST7796S (Waveshare 3.5" 320 x 480) in landscape, SPI1 master with DMA.
 * Start-up sequence: the one from the official Waveshare RP2350-Touch-LCD-3.5 example
 * (same controller, same panel). MADCTL 0x28 = landscape, 0xE8 = landscape upside down.
 */
#include "lcd.h"
#include "board.h"

#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/dma.h"
#include "hardware/pwm.h"
#include "hardware/gpio.h"

static int dma_ch = -1;

static inline void cs(bool active) { gpio_put(PIN_LCD_CS, !active); }
static inline void dc(bool data) { gpio_put(PIN_LCD_DC, data); }

static void wait_idle(void) {
    while (spi_is_busy(LCD_SPI)) tight_loop_contents();
}

static void cmd(uint8_t c, const uint8_t *data, int n) {
    spi_set_format(LCD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    cs(true);
    dc(false);
    spi_write_blocking(LCD_SPI, &c, 1);
    if (n) {
        dc(true);
        spi_write_blocking(LCD_SPI, data, n);
    }
    wait_idle();
    cs(false);
}

static void cmd1(uint8_t c, uint8_t v) { cmd(c, &v, 1); }

void lcd_backlight(uint8_t level) {
    pwm_set_gpio_level(PIN_LCD_BL, (uint16_t)level * level);  /* roughly gamma 2 curve */
}

void lcd_orientation(bool rotated, bool invert) {
    cmd1(0x36, rotated ? 0xE8 : 0x28);
    cmd(invert ? 0x21 : 0x20, NULL, 0);
}

/* Without the board 5 V the display is off: its inputs stay at ground */
void lcd_pins_idle(void) {
    static const uint8_t p[] = { PIN_LCD_SCK, PIN_LCD_MOSI, PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST, PIN_LCD_BL };
    for (unsigned i = 0; i < sizeof p; i++) { gpio_init(p[i]); gpio_put(p[i], 0); gpio_set_dir(p[i], GPIO_OUT); }
}

void lcd_init(void) {
    static bool once;
    if (!once) { once = true; spi_init(LCD_SPI, LCD_SPI_HZ); dma_ch = dma_claim_unused_channel(true); }
    lcd_pins_idle();
    gpio_put(PIN_LCD_CS, 1);
    gpio_put(PIN_LCD_DC, 1);
    gpio_set_function(PIN_LCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_LCD_MOSI, GPIO_FUNC_SPI);

    gpio_set_function(PIN_LCD_BL, GPIO_FUNC_PWM);        /* 16 bits, about 2.3 kHz */
    uint slice = pwm_gpio_to_slice_num(PIN_LCD_BL);
    pwm_set_wrap(slice, 65535);
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_gpio_level(PIN_LCD_BL, 0);
    pwm_set_enabled(slice, true);

    gpio_put(PIN_LCD_RST, 0); sleep_ms(20);
    gpio_put(PIN_LCD_RST, 1); sleep_ms(120);

    /* length, command, data */
    static const uint8_t seq[] = {
        1, 0x3A, 0x05,   1, 0xF0, 0xC3,   1, 0xF0, 0x96,   1, 0xB4, 0x01,   1, 0xB7, 0xC6,
        2, 0xC0, 0x80, 0x45,   1, 0xC1, 0x13,   1, 0xC2, 0xA7,   1, 0xC5, 0x0A,
        8, 0xE8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33,
        14, 0xE0, 0xD0, 0x08, 0x0F, 0x06, 0x06, 0x33, 0x30, 0x33, 0x47, 0x17, 0x13, 0x13, 0x2B, 0x31,
        14, 0xE1, 0xD0, 0x0A, 0x11, 0x0B, 0x09, 0x07, 0x2F, 0x33, 0x47, 0x38, 0x15, 0x16, 0x2C, 0x32,
        1, 0xF0, 0x3C,   1, 0xF0, 0x69,   0xFF
    };
    for (const uint8_t *p = seq; *p != 0xFF; p += 2 + *p) cmd(p[1], p + 2, p[0]);
    sleep_ms(120);
    cmd(0x11, NULL, 0); sleep_ms(120);                   /* leave sleep mode */
    cmd(0x29, NULL, 0);                                  /* display on */
}

static void set_window(int x0, int y0, int x1, int y1) {
    uint8_t ca[4] = { (uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1 };
    uint8_t ra[4] = { (uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1 };
    cmd(0x2A, ca, 4);   /* CASET */
    cmd(0x2B, ra, 4);   /* RASET */
}

void lcd_blit(int x, int y, int w, int h, const uint16_t *px, int stride_px) {
    if (w <= 0 || h <= 0) return;
    set_window(x, y, x + w - 1, y + h - 1);
    spi_set_format(LCD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    cs(true);
    dc(false);
    uint8_t c = 0x2C;   /* RAMWR */
    spi_write_blocking(LCD_SPI, &c, 1);
    wait_idle();
    dc(true);
    /* Data as 16-bit words: the SPI sends the MSB first = the big-endian RGB565 expected */
    spi_set_format(LCD_SPI, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    dma_channel_config cfg = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_dreq(&cfg, spi_get_dreq(LCD_SPI, true));
    channel_config_set_read_increment(&cfg, true);
    channel_config_set_write_increment(&cfg, false);

    if (stride_px == w) {
        dma_channel_configure(dma_ch, &cfg, &spi_get_hw(LCD_SPI)->dr, px, (uint)(w * h), true);
        dma_channel_wait_for_finish_blocking(dma_ch);
    } else {
        for (int row = 0; row < h; row++) {
            dma_channel_configure(dma_ch, &cfg, &spi_get_hw(LCD_SPI)->dr, px + row * stride_px, (uint)w, true);
            dma_channel_wait_for_finish_blocking(dma_ch);
        }
    }
    wait_idle();
    /* empty the RX FIFO (the SPI master receives "ghost" bytes) */
    while (spi_is_readable(LCD_SPI)) (void)spi_get_hw(LCD_SPI)->dr;
    spi_get_hw(LCD_SPI)->icr = SPI_SSPICR_RORIC_BITS;
    cs(false);
}

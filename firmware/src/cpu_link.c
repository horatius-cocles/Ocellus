/*
 * cpu_link.c - SPI0 slave + DMA, triple buffer shared with core 1.
 *
 * Sequence on the Linux side (drivers/gpu/drm/tiny/flipper-one-display.c):
 *   gpiod_set_value(active, 1)  -> FRAME_ACTIVE# goes to 0
 *   spi_write(37,152 bytes)     -> CS# low during the whole transfer
 *   gpiod_set_value(active, 0)  -> FRAME_ACTIVE# back to 1
 * Falling edge: the DMA is (re)armed to the write buffer.
 * Rising edge:  if the DMA received everything, the frame becomes "ready".
 */
#include "cpu_link.h"
#include "board.h"

#include "pico/stdlib.h"
#include "pico/sync.h"
#include "hardware/spi.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"

static uint8_t bufs[3][CPU_FB_SIZE] __attribute__((aligned(4)));
static int idx_write = 0;          /* buffer targeted by the DMA */
static int idx_ready = -1;         /* last complete frame not yet consumed */
static int idx_read = 2;           /* buffer being displayed (core 1) */
static volatile bool have_frame;
static critical_section_t cs;
static int dma_ch = -1;
static volatile bool enabled;
static cpu_link_stats_t stats;

static void drain_fifo(void) {
    while (spi_is_readable(CPU_SPI)) (void)spi_get_hw(CPU_SPI)->dr;
}

static void arm_dma(void) {
    dma_channel_abort(dma_ch);
    drain_fifo();
    dma_channel_set_write_addr(dma_ch, bufs[idx_write], false);
    dma_channel_set_trans_count(dma_ch, CPU_FB_SIZE, true);
}

void cpu_link_init(void) {
    critical_section_init(&cs);

    /* Pins as inputs while the CM5 is not powered */
    gpio_init(PIN_CPU_SPI_RX);
    gpio_init(PIN_CPU_SPI_CS);
    gpio_init(PIN_CPU_SPI_SCK);
    gpio_init(PIN_CPU_FRAME_ACT_N);
    gpio_set_dir(PIN_CPU_FRAME_ACT_N, GPIO_IN);
    gpio_disable_pulls(PIN_CPU_FRAME_ACT_N);

    spi_init(CPU_SPI, 1000000);           /* the frequency has no effect in slave mode */
    spi_set_slave(CPU_SPI, true);
    spi_set_format(CPU_SPI, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);

    dma_ch = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_dreq(&c, spi_get_dreq(CPU_SPI, false));
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    dma_channel_configure(dma_ch, &c, bufs[idx_write], &spi_get_hw(CPU_SPI)->dr, CPU_FB_SIZE, false);
    enabled = false;
    /* Initial state = CM5 unpowered: input buffers off (see cpu_link_enable) */
    gpio_set_input_enabled(PIN_CPU_SPI_RX, false);
    gpio_set_input_enabled(PIN_CPU_SPI_CS, false);
    gpio_set_input_enabled(PIN_CPU_SPI_SCK, false);
    gpio_set_input_enabled(PIN_CPU_FRAME_ACT_N, false);
}

void cpu_link_enable(bool en) {
    if (en == enabled) return;
    enabled = en;
    if (en) {
        gpio_set_input_enabled(PIN_CPU_FRAME_ACT_N, true);
        gpio_set_function(PIN_CPU_SPI_RX, GPIO_FUNC_SPI);   /* also re-enables the input buffer */
        gpio_set_function(PIN_CPU_SPI_CS, GPIO_FUNC_SPI);
        gpio_set_function(PIN_CPU_SPI_SCK, GPIO_FUNC_SPI);
        /* GP19 is NOT set to its SPI function: the MCU never sends data back
         * (the CM5 MISO pin is reserved for the expansion modules). */
        gpio_set_irq_enabled(PIN_CPU_FRAME_ACT_N, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true);
        arm_dma();
    } else {
        gpio_set_irq_enabled(PIN_CPU_FRAME_ACT_N, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, false);
        dma_channel_abort(dma_ch);
        gpio_set_function(PIN_CPU_SPI_RX, GPIO_FUNC_SIO);
        gpio_set_function(PIN_CPU_SPI_CS, GPIO_FUNC_SIO);
        gpio_set_function(PIN_CPU_SPI_SCK, GPIO_FUNC_SIO);
        gpio_set_dir(PIN_CPU_SPI_RX, GPIO_IN);
        gpio_set_dir(PIN_CPU_SPI_CS, GPIO_IN);
        gpio_set_dir(PIN_CPU_SPI_SCK, GPIO_IN);
        /* CM5 unpowered: input buffers off. An RP2350 input (revision A2, erratum RP2350-E9) can
         * otherwise source about 0.1 mA into an undriven line, hence into the inputs of a CM5 that
         * is off. */
        gpio_set_input_enabled(PIN_CPU_SPI_RX, false);
        gpio_set_input_enabled(PIN_CPU_SPI_CS, false);
        gpio_set_input_enabled(PIN_CPU_SPI_SCK, false);
        gpio_set_input_enabled(PIN_CPU_FRAME_ACT_N, false);
        cpu_link_forget_frame();
    }
}

static volatile bool want_resend;
bool cpu_link_take_resend(void) {
    bool r = want_resend;
    want_resend = false;
    return r;
}

void cpu_link_gpio_irq(uint32_t events) {
    if (!enabled) return;
    if (events & GPIO_IRQ_EDGE_FALL) {
        /* Start of frame: begin again in the write buffer */
        arm_dma();
    }
    if (events & GPIO_IRQ_EDGE_RISE) {
        uint32_t remaining = dma_channel_hw_addr(dma_ch)->transfer_count & 0x0FFFFFFF;
        bool busy = dma_channel_is_busy(dma_ch);
        if (!busy && remaining == 0) {
            critical_section_enter_blocking(&cs);
            /* the written frame becomes "ready"; the previous "ready" one (unread) is recycled */
            int done = idx_write;
            int spare = (idx_ready >= 0) ? idx_ready : (3 - done - idx_read);
            idx_ready = done;
            idx_write = spare;
            have_frame = true;
            critical_section_exit(&cs);
            stats.frames_ok++;
        } else {
            stats.frames_short++;
            want_resend = true;   /* truncated frame: ui.c asks Linux for the frame again */
        }
        if (spi_is_readable(CPU_SPI)) stats.frames_overrun++;
        arm_dma();
    }
}

const uint8_t *cpu_link_take_frame(void) {
    const uint8_t *p = NULL;
    critical_section_enter_blocking(&cs);
    if (idx_ready >= 0) {
        int old_read = idx_read;
        idx_read = idx_ready;
        idx_ready = -1;
        /* the old read buffer is free again: it will be picked as "spare" */
        (void)old_read;
        p = bufs[idx_read];
    }
    critical_section_exit(&cs);
    return p;
}

bool cpu_link_has_frame(void) { return have_frame; }

void cpu_link_forget_frame(void) {
    critical_section_enter_blocking(&cs);
    have_frame = false;
    idx_ready = -1;
    critical_section_exit(&cs);
}

cpu_link_stats_t cpu_link_stats(void) { return stats; }

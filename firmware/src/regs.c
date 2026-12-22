/*
 * regs.c - I2C slave 0x69 and Flipper One compatible register file.
 * See regs.h for the protocol.
 */
#include "regs.h"
#include "board.h"
#include <stddef.h>

#include "pico/stdlib.h"
#include "pico/i2c_slave.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"

/* Access to the receive FIFO. The raw IC_DATA_CMD word is read: its bit 11
 * (FIRST_DATA_BYTE) marks the first byte received after the address, hence the start
 * of a new write. The host test (test/test_regs.c) provides its own versions. */
#ifdef OCELLUS_HOST_TEST
uint32_t test_rx_pop(void);
bool test_rx_avail(void);
#define rx_pop(i2c)   test_rx_pop()
#define rx_avail(i2c) test_rx_avail()
#define RX_FIRST      0x800u
#else
#define rx_pop(i2c)   (i2c_get_hw(i2c)->data_cmd)
#define rx_avail(i2c) (i2c_get_read_available(i2c) != 0)
#define RX_FIRST      I2C_IC_DATA_CMD_FIRST_DATA_BYTE_BITS
#endif

#define F_WRITABLE   0x01   /* the host may write */
#define F_RTC        0x02   /* read to clear (interrupt registers) */
#define F_COMPUTED   0x04   /* value computed on read (status) */

typedef struct {
    uint16_t addr;
    uint8_t flags;
    volatile uint16_t value;
} reg_t;

static reg_t regs[] = {
    {REG_STATUS,            F_COMPUTED, 0},
    {REG_CPUSTATE,          F_WRITABLE, CPU_UNKNOWN},
    {REG_VERSION,           0,          INTERCOM_VERSION},
    {REG_SYSRST_MODE,       F_WRITABLE, 0},
    {REG_SYSRST_DELAY,      F_WRITABLE, 0},
    {REG_INT_INPUT,         F_RTC,      0},
    {REG_INT_UCSI,          F_RTC,      0},
    {REG_INT_SYSTEM,        F_RTC,      0},
    {REG_MASK_INPUT,        F_WRITABLE, 0},
    {REG_MASK_UCSI,         F_WRITABLE, 0},
    {REG_MASK_SYSTEM,       F_WRITABLE, 0},
    {REG_BUTTONS,           0,          0},
    {REG_TOUCH_X,           0,          0},
    {REG_TOUCH_Y,           0,          0},
    {REG_TOUCH_Z,           0,          0},
    {REG_HEADSET,           0,          0},
    {REG_SWBUTTONS,         0,          0},
    {REG_LED_BR_LINK,       F_WRITABLE, 64},
    {REG_LED_BR_POWER,      F_WRITABLE, 32},
    {REG_LED_BR_WATT,       F_WRITABLE, 32},
    {REG_LED_COLOR_LINK1,   F_WRITABLE, 0},
    {REG_LED_COLOR_LINK1+2, F_WRITABLE, 0},
    {REG_LED_COLOR_LINK1+4, F_WRITABLE, 0},
    {REG_LED_COLOR_LINK1+6, F_WRITABLE, 0},
    {REG_LED_PATTERN_LINK1,   F_WRITABLE, 0},
    {REG_LED_PATTERN_LINK1+2, F_WRITABLE, 0},
    {REG_LED_PATTERN_LINK1+4, F_WRITABLE, 0},
    {REG_LED_PATTERN_LINK1+6, F_WRITABLE, 0},
    {REG_BACKLIGHT_LEVEL,   F_WRITABLE, 200},
    {REG_BACKLIGHT_TIMEOUT, F_WRITABLE, 0},    /* x100 ms; 0 = never off while Linux runs */
    {REG_BACKLIGHT_CONTROL, F_WRITABLE, 0},
    {REG_HAPTIC,            F_WRITABLE, 0},
    /* Firmware update over I2C not supported: status 0 = idle, version published */
    {REG_FWUPD_STATUS,      0,          0},
    {REG_FWUPD_VERSION,     0,          0},
    /* ++ extension */
    {REG_PP_MAGIC,          0,          PP_MAGIC},
    {REG_PP_FW_VERSION,     0,          0},
    {REG_PP_BATT_MV,        0,          0},
    {REG_PP_BATT_MA,        0,          0},
    {REG_PP_BATT_PCT,       0,          0xFFFF},
    {REG_PP_BATT_FLAGS,     0,          0},
    {REG_PP_VSYS_MV,        0,          0},
    {REG_PP_VBUS_MV,        0,          0},
    {REG_PP_CHARGE_STATE,   0,          0},
    {REG_PP_EXT_PORT,       F_WRITABLE, 0},
    {REG_PP_UPTIME_S,       0,          0},
    {REG_PP_SHUTDOWN_REQ,   0,          0},
    {REG_PP_TIME_LO,        F_WRITABLE, 0},
    {REG_PP_TIME_HI,        F_WRITABLE, 0},
    {REG_PP_HOST_TEMP,      F_WRITABLE, 0},
    {REG_PP_HOST_LOAD,      F_WRITABLE, 0},
    {REG_PP_HOST_MEM,       F_WRITABLE, 0},
    {REG_PP_HOST_DISK,      F_WRITABLE, 0},
    {REG_PP_HOST_FLAGS,     F_WRITABLE, 0},
    {REG_PP_HOST_BEAT,      F_WRITABLE, 0},
    {REG_PP_ACTION,         F_WRITABLE, 0},
    {REG_PP_ACTION_DONE,    F_WRITABLE, 0},
    {REG_PP_NOTIFY,         F_WRITABLE, 0},
    {REG_PP_CHARGE_LIMIT,   F_WRITABLE, 100},
};
#define NREGS (sizeof(regs) / sizeof(regs[0]))

regs_events_t regs_events;
static volatile uint8_t text[TEXT_SLOTS * TEXT_SLOT];

/* Texts are plain bytes: no byte order, no pairing */
static bool in_text(uint16_t a) { return a >= REG_PP_TEXT && a < REG_PP_TEXT + sizeof text; }

/* State of the I2C transaction (touched only in the ISR) */
static struct {
    uint32_t mem_addr;       /* current address (auto-incremented) */
    uint8_t addr_hi;
    uint8_t idx;             /* bytes received in the current transaction */
    uint8_t wr_lo;           /* pending low byte (write) */
    uint16_t wr_lo_addr;
    bool wr_lo_valid;
    uint16_t rd_latch;       /* high byte latched when the low byte is read */
    uint16_t rd_latch_addr;
    bool rd_latch_valid;
} xfer;

static volatile bool int_enabled;

static bool int_forced;           /* shutdown through gpio-shutdown on a Linux without our driver */

static reg_t *find(uint16_t addr) {
    for (unsigned i = 0; i < NREGS; i++)
        if (regs[i].addr == addr) return &regs[i];
    return NULL;
}

static uint16_t status_value(void) {
    uint16_t s = 0;
    if (find(REG_INT_INPUT)->value)  s |= 1u << STATUS_BIT_INPUT;
    if (find(REG_INT_UCSI)->value)   s |= 1u << STATUS_BIT_UCSI;
    if (find(REG_INT_SYSTEM)->value) s |= 1u << STATUS_BIT_SYSTEM;
    return s;
}

/* INT#: open drain. The line is never driven high (pull-up on the CM5 side).
 * It stays released until the Linux driver has used a register of the official map: with a plain
 * Raspberry Pi OS, nobody would clear it, and gpio-shutdown must find it high to see a press. */
static volatile bool driver;
static void int_update(void) {
    bool assert_ = int_forced || (int_enabled && driver && status_value() != 0);
    if (assert_) {
        gpio_put(PIN_CPU_INT_N, 0);
        gpio_set_dir(PIN_CPU_INT_N, GPIO_OUT);
    } else {
        gpio_set_dir(PIN_CPU_INT_N, GPIO_IN);
    }
}

static uint16_t reg_read16(reg_t *r) {
    if (r->flags & F_COMPUTED) return status_value();
    return r->value;
}

/* One byte read by the host (called in the ISR) */
static uint8_t read_byte(uint16_t addr) {
    if (in_text(addr)) return text[addr - REG_PP_TEXT];
    uint16_t base = addr & ~1u;
    if (addr & 1u) {
        if (xfer.rd_latch_valid && xfer.rd_latch_addr == base) {
            xfer.rd_latch_valid = false;
            return xfer.rd_latch >> 8;
        }
        reg_t *r = find(base);
        return r ? (reg_read16(r) >> 8) : 0;
    }
    reg_t *r = find(base);
    if (!r) return 0;
    uint16_t v = reg_read16(r);
    xfer.rd_latch = v;
    xfer.rd_latch_addr = base;
    xfer.rd_latch_valid = true;
    if (r->flags & F_RTC) {
        r->value = 0;           /* read = cleared */
        int_update();
    }
    return v & 0xFF;
}

static void on_host_write(reg_t *r, uint16_t v) {
    switch (r->addr) {
    case REG_CPUSTATE:
        if (v < CPU_NUM_STATES) { r->value = v; regs_events.cpustate_written = true; }
        return;
    case REG_MASK_INPUT: case REG_MASK_UCSI: case REG_MASK_SYSTEM:
        r->value = v; int_update();
        return;
    case REG_BACKLIGHT_LEVEL: case REG_BACKLIGHT_TIMEOUT: case REG_BACKLIGHT_CONTROL:
        r->value = v; regs_events.backlight_written = true;
        return;
    case REG_HAPTIC:
        r->value = v; regs_events.haptic_written = true;
        return;
    case REG_PP_EXT_PORT:        /* only the request is kept; cm5.c publishes the actual state */
        regs_events.ext_request = (v & EXT_PORT_ON) ? 1 : 0;
        regs_events.ext_written = true;
        return;
    case REG_PP_ACTION: r->value = 0; return;                       /* any write = taken */
    case REG_PP_CHARGE_LIMIT: r->value = v; regs_events.limit_written = true; return;
    case REG_PP_TIME_HI:      r->value = v; regs_events.time_written = true; return;
    case REG_PP_HOST_BEAT:    r->value = v; regs_events.beat_written = true; return;
    case REG_PP_ACTION_DONE:  r->value = v; regs_events.action_done = true; return;
    case REG_PP_NOTIFY:       r->value = v; regs_events.notify_written = true; return;
    default:
        r->value = v;
        if (r->addr >= REG_LED_BR_LINK && r->addr <= REG_LED_PATTERN_LINK1 + 6)
            regs_events.leds_written = true;
        return;
    }
}

/* One byte written by the host: the 16-bit value is applied on the high byte */
static void write_byte(uint16_t addr, uint8_t b) {
    if (in_text(addr)) { text[addr - REG_PP_TEXT] = b; return; }
    uint16_t base = addr & ~1u;
    if (!(addr & 1u)) {
        xfer.wr_lo = b; xfer.wr_lo_addr = base; xfer.wr_lo_valid = true;
        return;
    }
    reg_t *r = find(base);
    if (!r || !(r->flags & F_WRITABLE)) { xfer.wr_lo_valid = false; return; }
    uint16_t lo = (xfer.wr_lo_valid && xfer.wr_lo_addr == base) ? xfer.wr_lo : (r->value & 0xFF);
    xfer.wr_lo_valid = false;
    on_host_write(r, (uint16_t)(lo | ((uint16_t)b << 8)));
}

/* Handles one received byte. Returns true if it starts a new write. */
static bool rx_one(i2c_inst_t *i2c) {
    (void)i2c;
    uint32_t w = rx_pop(i2c);
    uint8_t b = (uint8_t)w;
    bool first = (w & RX_FIRST) != 0;
    if (first) { xfer.idx = 0; xfer.wr_lo_valid = false; }
    if (xfer.idx == 0) { xfer.addr_hi = b; xfer.idx = 1; }
    else if (xfer.idx == 1) {
        xfer.mem_addr = ((uint32_t)xfer.addr_hi << 8) | b;
        xfer.rd_latch_valid = false;
        xfer.idx = 2;
        if (!driver && xfer.mem_addr < REG_PP_MAGIC) { driver = true; int_update(); }
    } else {
        write_byte((uint16_t)xfer.mem_addr, b);
        xfer.mem_addr = (xfer.mem_addr + 1) & 0xFFFF;
    }
    return first;
}

static void i2c_handler(i2c_inst_t *i2c, i2c_slave_event_t event) {
    switch (event) {
    case I2C_SLAVE_RECEIVE:
        rx_one(i2c);
        break;
    case I2C_SLAVE_REQUEST:
        i2c_write_byte_raw(i2c, read_byte((uint16_t)xfer.mem_addr));
        xfer.mem_addr = (xfer.mem_addr + 1) & 0xFFFF;
        break;
    case I2C_SLAVE_FINISH: {
        /* The SDK ISR reports FINISH (START/STOP detected) BEFORE handling the bytes still in the
         * FIFO. A regmap read = [addr high, addr low] then a repeated START: if the "addr low" byte
         * is still in the FIFO at that point, it must be handled before the transaction is closed,
         * otherwise the read would start from a wrong address.
         * Conversely, a byte marked FIRST_DATA_BYTE already belongs to the next transaction:
         * in that case the counter is not reset. */
        bool fresh = false;
        while (rx_avail(i2c)) fresh = rx_one(i2c) || fresh;
        if (!fresh) {
            xfer.idx = 0;
            xfer.wr_lo_valid = false;
        }
        break;
    }
    default:
        break;
    }
}

void regs_init(void) {
    gpio_init(PIN_CPU_INT_N);
    gpio_set_dir(PIN_CPU_INT_N, GPIO_IN);
    gpio_disable_pulls(PIN_CPU_INT_N);
    int_enabled = false;
}

void regs_start(void) {
    /* No internal pull-ups: they are inside the CM5 (GPIO2 and GPIO3),
     * so the bus is unpowered when the CM5 is off. */
    regs_bus_connect(false);
    i2c_init(CPU_I2C, 400000);
    i2c_slave_init(CPU_I2C, CPU_I2C_ADDR, &i2c_handler);
}

void regs_bus_connect(bool on) {
    static const uint8_t pins[] = { PIN_CPU_I2C_SDA, PIN_CPU_I2C_SCL };
    for (unsigned i = 0; i < sizeof pins; i++) {
        if (on) {
            gpio_set_function(pins[i], GPIO_FUNC_I2C);     /* also re-enables the input buffer */
        } else {
            gpio_init(pins[i]);
            gpio_set_input_enabled(pins[i], false);        /* erratum E9, see cpu_link_enable */
        }
        gpio_disable_pulls(pins[i]);
    }
}

uint16_t regs_get(uint16_t addr) {
    uint32_t s = save_and_disable_interrupts();
    reg_t *r = find(addr & ~1u);
    uint16_t v = r ? reg_read16(r) : 0;
    restore_interrupts(s);
    return v;
}

void regs_set(uint16_t addr, uint16_t value) {
    uint32_t s = save_and_disable_interrupts();
    reg_t *r = find(addr & ~1u);
    if (r) r->value = value;
    restore_interrupts(s);
}

void regs_text(int offset, int len, char *out) {
    uint32_t s = save_and_disable_interrupts();
    for (int i = 0; i < len; i++) out[i] = (char)text[offset + i];
    restore_interrupts(s);
    out[len - 1] = 0;
}

void regs_raise(uint16_t int_reg, uint16_t bits) {
    uint32_t s = save_and_disable_interrupts();
    reg_t *r = find(int_reg);
    reg_t *m = find((uint16_t)(int_reg + 0x80));   /* 0x0100 -> mask 0x0180, etc. */
    if (r) {
        uint16_t mask = m ? m->value : 0;
        r->value |= bits & ~mask;
        int_update();
    }
    restore_interrupts(s);
}

/* The INT# pull-up (R8, 10 k) goes to the CM5 3.3 V: with the line released, its level tells whether
 * the CM5 is powered. Released for about 10 us, invisible to Linux (level interrupt).
 * The input buffer is enabled only while reading: on RP2350 revision A2 (erratum E9), an enabled
 * input can otherwise hold the line around 2 V while the rail is at 0. */
bool regs_sample_cm5_rail(void) {
    uint32_t s = save_and_disable_interrupts();
    gpio_set_input_enabled(PIN_CPU_INT_N, false);
    gpio_set_dir(PIN_CPU_INT_N, GPIO_IN);
    busy_wait_us_32(8);
    gpio_set_input_enabled(PIN_CPU_INT_N, true);
    busy_wait_us_32(1);
    bool up = gpio_get(PIN_CPU_INT_N);
    gpio_set_input_enabled(PIN_CPU_INT_N, false);
    int_update();
    restore_interrupts(s);
    return up;
}

void regs_int_force(bool on) {
    uint32_t s = save_and_disable_interrupts();
    int_forced = on;
    int_update();
    restore_interrupts(s);
}

void regs_int_enable(bool en) {
    uint32_t s = save_and_disable_interrupts();
    int_enabled = en;
    int_update();
    restore_interrupts(s);
}

bool regs_driver(void) { return driver; }

/* The Pico restarted while Linux was running: its driver writes its registers again */
void regs_resume(void) {
    uint32_t s = save_and_disable_interrupts();
    driver = true;
    find(REG_INT_SYSTEM)->value = INT_SYSTEM_RESET;
    int_update();
    restore_interrupts(s);
}

void regs_host_reset(void) {
    uint32_t s = save_and_disable_interrupts();
    driver = false;
    find(REG_CPUSTATE)->value = CPU_UNKNOWN;
    find(REG_INT_INPUT)->value = 0;
    find(REG_INT_UCSI)->value = 0;
    find(REG_INT_SYSTEM)->value = 0;
    find(REG_MASK_INPUT)->value = 0;
    find(REG_MASK_UCSI)->value = 0;
    find(REG_MASK_SYSTEM)->value = 0;
    find(REG_SYSRST_MODE)->value = 0;
    find(REG_PP_SHUTDOWN_REQ)->value = 0;
    find(REG_PP_ACTION)->value = 0;
    for (unsigned i = 0; i < sizeof text; i++) text[i] = 0;
    for (uint16_t a = REG_LED_COLOR_LINK1; a <= REG_LED_PATTERN_LINK1 + 6; a += 2) { reg_t *r = find(a); if (r) r->value = 0; }
    regs_events.beat_written = false;
    /* Like the official MCU (host.c): every MCU (re)start is reported to the kernel with
     * INT_SYSTEM_RESET, which then does a regcache_sync (cpustate, masks). */
    find(REG_INT_SYSTEM)->value = INT_SYSTEM_RESET;
    int_update();
    restore_interrupts(s);
}

#ifdef OCELLUS_HOST_TEST
void test_regs_text(int offset, const char *s);
void test_regs_text(int offset, const char *s) { do text[offset++] = (uint8_t)*s; while (*s++); }
#endif

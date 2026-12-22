/* i2c_sens.c - see i2c_sens.h */
#include "i2c_sens.h"
#include "board.h"
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

static bool powered;
static int fails;

static void bus_attach(void) {
    gpio_set_function(PIN_SENS_I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_SENS_I2C_SCL, GPIO_FUNC_I2C);
}

static void bus_detach(void) {
    gpio_init(PIN_SENS_I2C_SDA);
    gpio_init(PIN_SENS_I2C_SCL);
    gpio_disable_pulls(PIN_SENS_I2C_SDA);
    gpio_disable_pulls(PIN_SENS_I2C_SCL);
}

/* A slave interrupted in the middle of a read (Pico restarted) may hold SDA: 9 clock pulses
 * then a STOP release it. */
static void bus_recover(void) {
    bus_detach();
    for (int i = 0; i < 9 && !gpio_get(PIN_SENS_I2C_SDA); i++) {
        gpio_set_dir(PIN_SENS_I2C_SCL, GPIO_OUT); busy_wait_us_32(5);
        gpio_set_dir(PIN_SENS_I2C_SCL, GPIO_IN);  busy_wait_us_32(5);
    }
    gpio_set_dir(PIN_SENS_I2C_SDA, GPIO_OUT); busy_wait_us_32(5);
    gpio_set_dir(PIN_SENS_I2C_SDA, GPIO_IN);  busy_wait_us_32(5);
    bus_attach();
}

void sens_init(void) {
    i2c_init(SENS_I2C, SENS_I2C_HZ);
    bus_detach();
}

void sens_set_powered(bool on) {
    if (on == powered) return;
    powered = on;
    fails = 0;
    if (on) bus_recover(); else bus_detach();
}
bool sens_powered(void) { return powered; }

static bool done(bool ok, int err) {
    if (ok) { fails = 0; return true; }
    /* A missing address answers fast (NACK); only timeouts reveal a stuck bus */
    if (err == PICO_ERROR_TIMEOUT && ++fails >= 3) { fails = 0; bus_recover(); }
    return false;
}

bool sens_rd(uint8_t addr, uint8_t reg, uint8_t *d, int n) {
    if (!powered) return false;
    int r = i2c_write_timeout_us(SENS_I2C, addr, &reg, 1, true, 3000);
    if (r != 1) return done(false, r);
    r = i2c_read_timeout_us(SENS_I2C, addr, d, (size_t)n, false, 5000);
    return done(r == n, r);
}

bool sens_wr(uint8_t addr, uint8_t reg, const uint8_t *d, int n) {
    uint8_t b[8];
    if (!powered || n > (int)sizeof b - 1) return false;
    b[0] = reg;
    memcpy(b + 1, d, (size_t)n);
    int r = i2c_write_timeout_us(SENS_I2C, addr, b, (size_t)n + 1, false, 5000);
    return done(r == n + 1, r);
}
bool sens_wr1(uint8_t addr, uint8_t reg, uint8_t v) { return sens_wr(addr, reg, &v, 1); }

int sens_scan(uint8_t *found, int max) {
    int n = 0;
    if (!powered) return 0;
    for (uint8_t a = 0x08; a < 0x78 && n < max; a++) {
        uint8_t x;
        if (i2c_read_timeout_us(SENS_I2C, a, &x, 1, false, 2000) == 1) found[n++] = a;
    }
    return n;
}

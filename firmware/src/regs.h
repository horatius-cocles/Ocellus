/*
 * I2C register file compatible with "Flipper One MCU intercom" v0x0001.
 *
 * Reproduces the protocol of the official firmware (flipperone-mcu-firmware,
 * applications/services/i2c_intercom/i2c_registers_map.h) and of the Linux driver
 * drivers/mfd/flipper-one-mcu.c:
 *   - slave address 0x69;
 *   - a write starts with the 16-bit register address, high byte first,
 *     the following bytes go to consecutive addresses;
 *   - a read serves bytes from the current address, auto-incremented;
 *   - 16-bit registers, little-endian (low byte at the even address);
 *   - read-to-clear interrupt registers + mask registers;
 *   - the INT# line is low while the status register 0x0000 is non-zero.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* --- Official map (identical to the Flipper One firmware) --- */
#define REG_STATUS               0x0000
#define   STATUS_BIT_INPUT       0
#define   STATUS_BIT_UCSI        1
#define   STATUS_BIT_SYSTEM      2
#define REG_CPUSTATE             0x0040
#define REG_VERSION              0x0080
#define   INTERCOM_VERSION       0x0001
#define REG_SYSRST_MODE          0x0092
#define REG_SYSRST_DELAY         0x0094
#define REG_INT_INPUT            0x0100
#define   INT_INPUT_BUTTONS      (1u << 0)
#define   INT_INPUT_TOUCHPAD     (1u << 1)
#define   INT_INPUT_HEADPHONES   (1u << 2)
#define   INT_INPUT_SWBUTTONS    (1u << 3)
#define REG_INT_UCSI             0x0102
#define REG_INT_SYSTEM           0x0104
#define   INT_SYSTEM_RESET       (1u << 0)
#define   INT_SYSTEM_FRAME       (1u << 1)
#define REG_MASK_INPUT           0x0180
#define REG_MASK_UCSI            0x0182
#define REG_MASK_SYSTEM          0x0184
#define REG_BUTTONS              0x0200
#define REG_TOUCH_X              0x0202
#define REG_TOUCH_Y              0x0204
#define REG_TOUCH_Z              0x0206
#define REG_HEADSET              0x0208
#define REG_SWBUTTONS            0x020A
#define REG_LED_BR_LINK          0x0300
#define REG_LED_BR_POWER         0x0302
#define REG_LED_BR_WATT          0x0304
#define REG_LED_COLOR_LINK1      0x0310   /* .. 0x0316, RGB565 */
#define REG_LED_PATTERN_LINK1    0x0320   /* .. 0x0326 */
#define REG_BACKLIGHT_LEVEL      0x0350
#define REG_BACKLIGHT_TIMEOUT    0x0352
#define REG_BACKLIGHT_CONTROL    0x0354
#define REG_HAPTIC               0x0400
#define REG_FWUPD_STATUS         0xF000
#define REG_FWUPD_VERSION        0xF002

/* Button register bits (names from the Linux driver flipper-one-input.c) */
#define BTN_VIEW      (1u << 0)   /* KEY_X */
#define BTN_ESCAPE    (1u << 1)   /* KEY_Z */
#define BTN_POWER_SK  (1u << 2)   /* KEY_C  ("Power" soft key) */
#define BTN_EDIT      (1u << 3)   /* KEY_V */
#define BTN_RUN       (1u << 4)   /* KEY_B */
#define BTN_APPSWITCH (1u << 5)   /* KEY_TAB */
#define BTN_BACK      (1u << 6)   /* KEY_BACKSPACE */
#define BTN_DOWN      (1u << 7)   /* KEY_DOWN */
#define BTN_RIGHT     (1u << 8)   /* KEY_RIGHT */
#define BTN_OK        (1u << 9)   /* KEY_ENTER */
#define BTN_LEFT      (1u << 10)  /* KEY_LEFT */
#define BTN_UP        (1u << 11)  /* KEY_UP */
#define BTN_PTT       (1u << 12)  /* KEY_A */
#define SWBTN_POWER   (1u << 0)   /* KEY_POWER (hardware button) */

/* CPU states (enum fomcu_cpu_states of the Linux driver) */
enum cpu_state {
    CPU_UNKNOWN = 0, CPU_BOOTLOADER, CPU_KERNEL_INIT, CPU_ONLINE,
    CPU_SUSPEND_REQ, CPU_SUSPEND, CPU_REBOOT_REQ, CPU_POWEROFF_REQ,
    CPU_SHUTTING_DOWN, CPU_POWERED_OFF, CPU_RESTARTING, CPU_KEXEC_REQ,
    CPU_PIVOT_REQ, CPU_NUM_STATES
};

/* --- "++" extension (outside the official map, read/write with i2ctransfer -f) --- */
#define REG_PP_MAGIC             0x8000   /* reads 0xF122 */
#define   PP_MAGIC               0xF122
#define REG_PP_FW_VERSION        0x8002   /* major<<8 | minor */
#define REG_PP_BATT_MV           0x8010   /* pack voltage (mV) */
#define REG_PP_BATT_MA           0x8012   /* current (mA, signed: + = discharging) */
#define REG_PP_BATT_PCT          0x8014   /* 0..100, 0xFFFF = unknown */
#define REG_PP_BATT_FLAGS        0x8016   /* bit0 sensor present, bit1 low, bit2 critical */
#define   BATT_FLAG_PRESENT      (1u << 0)
#define   BATT_FLAG_LOW          (1u << 1)
#define   BATT_FLAG_CRITICAL     (1u << 2)
#define   BATT_FLAG_EXT_POWER    (1u << 3)   /* external power present */
#define   BATT_FLAG_CHARGING     (1u << 4)   /* external power present AND charging allowed */
#define REG_PP_VSYS_MV           0x8018   /* Pico VSYS (mV) */
#define REG_PP_VBUS_MV           0x801C   /* V2: USB-C voltage seen by the charger (mV) */
#define REG_PP_CHARGE_STATE      0x801E   /* V2: BQ25798 CHG_STAT (0 = not charging, 7 = done) */
#define REG_PP_EXT_PORT          0x8050   /* V2: expansion port J10; write 1 or 0, read back the actual state */
#define   EXT_PORT_ON            (1u << 0)
#define   EXT_PORT_FAULT         (1u << 1)   /* cut by an overcurrent */
#define REG_PP_UPTIME_S          0x8030   /* seconds since the MCU started (low 16 bits) */
#define REG_PP_SHUTDOWN_REQ      0x8040   /* the Pico asks Linux for: 1 = a clean shutdown, 2 = a restart (read by ocellusd) */

/* Written by the Ocellus service of Linux (linux/services/ocellusd). All optional. */
#define REG_PP_TIME_LO           0x8060   /* local time, seconds since 1970, low half first */
#define REG_PP_TIME_HI           0x8062   /* writing the high half sets the clock of the Pico */
#define REG_PP_HOST_TEMP         0x8070   /* CM5 temperature, tenths of a degree */
#define REG_PP_HOST_LOAD         0x8072   /* processor load, % */
#define REG_PP_HOST_MEM          0x8074   /* memory used, % */
#define REG_PP_HOST_DISK         0x8076   /* system disk used, % */
#define REG_PP_HOST_FLAGS        0x8078
#define   HOST_FLAG_UNDERVOLT    (1u << 0)   /* now; bits 0 to 3 follow vcgencmd get_throttled */
#define   HOST_FLAG_CAPPED       (1u << 1)
#define   HOST_FLAG_THROTTLED    (1u << 2)
#define   HOST_FLAG_HOT          (1u << 3)
#define REG_PP_HOST_BEAT         0x807A   /* written last, every few seconds: the values above are fresh */
#define REG_PP_ACTION            0x8080   /* read by Linux: number of the action asked on the screen, 0 = none. Write 0 to take it */
#define REG_PP_ACTION_DONE       0x8082   /* written by Linux: number | status << 8 (0 = done); number 0 = nothing is running */
#define REG_PP_NOTIFY            0x8084   /* written by Linux: 1 = message, 2 = warning; the text is in TEXT_NOTE */
#define REG_PP_CHARGE_LIMIT      0x8086   /* 80, 90 or 100 % */
/* 24 texts of 32 bytes, UTF-8, zero-terminated */
#define REG_PP_TEXT              0x8100
#define   TEXT_SLOT              32
#define   TEXT_SLOTS             24
#define   TEXT_HOSTNAME          0
#define   TEXT_IP                1
#define   TEXT_WIFI              2
#define   TEXT_OS                3
#define   TEXT_NOTE              4        /* two slots: 63 characters */
#define   TEXT_ACTION            8        /* 12 actions: 24 bytes of name + 8 bytes of state. A name starting with ! asks for a confirmation */
#define   ACTIONS_MAX            12
#define   ACTION_NAME            24

#define REG_ADDR_SPACE           0x10000

void regs_init(void);
/* Starts the I2C slave; call once all default values are set */
void regs_start(void);

uint16_t regs_get(uint16_t addr);
void regs_set(uint16_t addr, uint16_t value);
/* Copies a text received from Linux; the result is always terminated */
void regs_text(int offset, int len, char *out);
/* Raises interrupt bits (unless masked) and updates INT# */
void regs_raise(uint16_t int_reg, uint16_t bits);

/* Events produced by the host, consumed by the main loop */
typedef struct {
    volatile bool cpustate_written;
    volatile bool backlight_written;
    volatile bool leds_written;
    volatile bool haptic_written;
    volatile bool ext_written;
    volatile uint8_t ext_request;
    volatile bool time_written;
    volatile bool beat_written;
    volatile bool action_done;
    volatile bool notify_written;
    volatile bool limit_written;
} regs_events_t;
extern regs_events_t regs_events;

/* Enables/disables driving INT# (disabled when the CM5 is unpowered) */
void regs_int_enable(bool en);
/* Connects the I2C slave pins; disconnected (high impedance) while the CM5 is unpowered */
void regs_bus_connect(bool on);
/* CM5 3.3 V present? (see regs.c) */
bool regs_sample_cm5_rail(void);
/* Forces INT# low: a press for the gpio-shutdown overlay of a Linux without the Ocellus driver */
void regs_int_force(bool on);
/* True once the Flipper One driver of Linux has used the registers since the CM5 was powered */
bool regs_driver(void);
/* After a restart of the Pico with that driver running: asks it for its registers again */
void regs_resume(void);
/* Resets the "host" state (CPU off): masks, CPU state, interrupts */
void regs_host_reset(void);

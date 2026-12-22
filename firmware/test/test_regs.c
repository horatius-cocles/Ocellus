/* Host test of the I2C protocol: simulates the transactions of the Linux regmap
 * (reg_bits=16, val_bits=16, little-endian) against regs.c. */
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "regs.h"
#include "board.h"
#include "pico/i2c_slave.h"
#include "pico/stdlib.h"

i2c_inst_t *i2c0 = (void*)1, *i2c1 = (void*)2;
static i2c_slave_handler_t H;
static uint8_t tx_byte;
/* Simulated receive FIFO: IC_DATA_CMD words (bit 11 = first byte of a write) */
static uint32_t fifo[16]; static int fifo_n;
static bool use_first_flag, next_first = true;
uint32_t test_rx_pop(void){ assert(fifo_n>0); uint32_t w=fifo[0]; for(int i=1;i<fifo_n;i++) fifo[i-1]=fifo[i]; fifo_n--; return w; }
bool test_rx_avail(void){ return fifo_n>0; }
static int int_dir = 0, int_val = 1;
static bool rail = true, input_on;      /* pull-up R8 to the CM5 3.3 V; RP2350 input buffer */
absolute_time_t get_absolute_time(void){return 0;}
void gpio_pull_up(unsigned p){(void)p;} static bool pin_in[32]; static int pin_fn[32];
void gpio_set_input_enabled(unsigned p,bool e){pin_in[p]=e;if(p==PIN_CPU_INT_N)input_on=e;}
bool gpio_get(unsigned p){(void)p; return int_dir?int_val:rail;}
void i2c_write_byte_raw(i2c_inst_t *i, uint8_t v){(void)i;tx_byte=v;}
unsigned i2c_init(i2c_inst_t *i, unsigned b){(void)i;return b;}
void i2c_slave_init(i2c_inst_t *i, uint8_t a, i2c_slave_handler_t h){(void)i;assert(a==0x69);H=h;}
void gpio_init(unsigned p){pin_in[p]=true;pin_fn[p]=-1;} void gpio_disable_pulls(unsigned p){(void)p;}
void gpio_set_function(unsigned p,int f){pin_in[p]=true;pin_fn[p]=f;}
void gpio_set_dir(unsigned p,bool o){ if(p==PIN_CPU_INT_N) int_dir=o; }
void gpio_put(unsigned p,bool v){ if(p==PIN_CPU_INT_N) int_val=v; }
static int int_asserted(void){ return int_dir && !int_val; }

/* queue(): the byte enters the FIFO; send(): ... and the ISR handles it at once */
static void queue(uint8_t b){ fifo[fifo_n++] = b | ((use_first_flag && next_first) ? 0x800u : 0); next_first=false; }
static void send(uint8_t b){ queue(b); H(i2c0, I2C_SLAVE_RECEIVE); }
static uint8_t req(void){ H(i2c0, I2C_SLAVE_REQUEST); return tx_byte; }
static void fin(void){ H(i2c0, I2C_SLAVE_FINISH); next_first=true; }
static uint16_t rd(uint16_t a){ send(a>>8); send(a&0xff); fin(); uint8_t lo=req(); uint8_t hi=req(); fin(); return lo|(hi<<8); }
static void wr(uint16_t a, uint16_t v){ send(a>>8); send(a&0xff); send(v&0xff); send(v>>8); fin(); }

int main(void){
    regs_init(); regs_start();
    assert(rd(REG_VERSION)==0x0001);
    assert(rd(REG_PP_MAGIC)==PP_MAGIC);
    assert(rd(0x1234)==0);                      /* unknown register: 0 */
    wr(REG_CPUSTATE, CPU_KERNEL_INIT);
    assert(rd(REG_CPUSTATE)==CPU_KERNEL_INIT && regs_events.cpustate_written);
    wr(REG_VERSION, 0x5555); assert(rd(REG_VERSION)==1);  /* read-only */

    regs_int_enable(true);
    assert(!int_asserted());
    regs_set(REG_BUTTONS, 0x0200);
    regs_raise(REG_INT_INPUT, INT_INPUT_BUTTONS);
    assert(int_asserted());
    assert(rd(REG_STATUS)==0x0001);
    assert(rd(REG_INT_INPUT)==INT_INPUT_BUTTONS);   /* read = cleared */
    assert(!int_asserted());
    assert(rd(REG_INT_INPUT)==0);
    assert(rd(REG_BUTTONS)==0x0200);

    wr(REG_MASK_SYSTEM, INT_SYSTEM_FRAME);        /* masked: no INT */
    regs_raise(REG_INT_SYSTEM, INT_SYSTEM_FRAME);
    assert(!int_asserted() && rd(REG_STATUS)==0);
    wr(REG_MASK_SYSTEM, 0);
    regs_raise(REG_INT_SYSTEM, INT_SYSTEM_FRAME|INT_SYSTEM_RESET);
    assert(int_asserted() && rd(REG_STATUS)==0x0004);
    assert(rd(REG_INT_SYSTEM)==3 && !int_asserted());

    /* burst write: 2 consecutive registers */
    send(0x03); send(0x10); send(0x1F); send(0xF8); send(0xE0); send(0x07); fin();
    assert(rd(REG_LED_COLOR_LINK1)==0xF81F && rd(REG_LED_COLOR_LINK1+2)==0x07E0);
    assert(regs_events.leds_written);
    /* burst read */
    send(0x03); send(0x10); fin();
    uint8_t b[4]; for(int i=0;i<4;i++) b[i]=req(); fin();
    assert(b[0]==0x1F && b[1]==0xF8 && b[2]==0xE0 && b[3]==0x07);

    regs_int_enable(false);
    regs_raise(REG_INT_INPUT, 1); assert(!int_asserted());
    /* MCU/host restart: INT_SYSTEM_RESET set, masks cleared, INT active */
    regs_int_enable(true);
    regs_host_reset();
    assert(!int_asserted() && !regs_driver());        /* no driver yet: gpio-shutdown must find the line high */
    regs_raise(REG_INT_INPUT, INT_INPUT_SWBUTTONS); assert(!int_asserted());
    regs_int_force(true); assert(int_asserted()); regs_int_force(false); assert(!int_asserted());   /* a press, seen each time */
    assert(rd(REG_PP_MAGIC)==PP_MAGIC && !int_asserted());   /* ocellusd alone is not the driver */
    assert(rd(REG_VERSION)==1 && int_asserted() && regs_driver());
    assert(rd(REG_INT_INPUT)==INT_INPUT_SWBUTTONS);
    assert(rd(REG_STATUS) & 0x0004);
    assert(rd(REG_INT_SYSTEM)==INT_SYSTEM_RESET);
    assert(rd(REG_INT_SYSTEM)==0 && !int_asserted());
    regs_resume(); assert(int_asserted() && rd(REG_INT_SYSTEM)==INT_SYSTEM_RESET && !int_asserted());   /* Pico restarted under Linux */

    /* --- Races with the SDK ISR (FINISH reported before the bytes still in the FIFO) --- */
    for (int pass = 0; pass < 2; pass++) {
        use_first_flag = pass;                    /* without, then with the FIRST_DATA_BYTE bit */
        regs_set(REG_BUTTONS, 0x0A50);
        /* 1. repeated START seen while "address low" is still in the FIFO */
        send(REG_BUTTONS>>8); queue(REG_BUTTONS&0xff); fin();
        assert(req()==0x50 && req()==0x0A); fin();
        /* 2. both address bytes still in the FIFO at the repeated START */
        queue(REG_PP_MAGIC>>8); queue(REG_PP_MAGIC&0xff); fin();
        assert(req()==(PP_MAGIC&0xff) && req()==(PP_MAGIC>>8)); fin();
        /* 3. complete write still in the FIFO at the STOP */
        queue(REG_LED_BR_LINK>>8); queue(REG_LED_BR_LINK&0xff); queue(0x21); queue(0x00); fin();
        assert(rd(REG_LED_BR_LINK)==0x21);
        assert(rd(REG_BUTTONS)==0x0A50);          /* the next transaction starts cleanly */
    }
    /* 4. with FIRST_DATA_BYTE: STOP + start of the next transaction seen together */
    use_first_flag = true;
    send(REG_LED_BR_LINK>>8); send(REG_LED_BR_LINK&0xff); send(0x33); send(0x00);
    next_first = true; queue(REG_VERSION>>8);     /* already in the FIFO when FINISH is reported */
    fin(); next_first = false;
    send(REG_VERSION&0xff); fin();
    assert(req()==0x01 && req()==0x00); fin();
    assert(rd(REG_LED_BR_LINK)==0x33);
    use_first_flag = false;

    /* Shutdown request (++ extension): read-only for the host, cleared by a host reset */
    regs_set(REG_PP_SHUTDOWN_REQ, 1);
    wr(REG_PP_SHUTDOWN_REQ, 0); assert(rd(REG_PP_SHUTDOWN_REQ)==1);
    regs_host_reset(); assert(rd(REG_PP_SHUTDOWN_REQ)==0);
    /* --- V2 additions --- */
    rd(REG_INT_SYSTEM);                      /* clears the RESET raised by regs_host_reset */
    assert(regs_sample_cm5_rail() && !input_on);
    rail=false; assert(!regs_sample_cm5_rail()); rail=true;
    regs_raise(REG_INT_INPUT, 1); assert(int_asserted());
    regs_sample_cm5_rail(); assert(int_asserted());         /* sampling leaves the line as it was */
    rd(REG_INT_INPUT); assert(!int_asserted());
    regs_int_force(true); assert(int_asserted()); regs_int_force(false); assert(!int_asserted());
    regs_events.ext_written=false;
    wr(REG_PP_EXT_PORT, 1); assert(regs_events.ext_written && regs_events.ext_request==1);
    regs_set(REG_PP_VBUS_MV, 9000); wr(REG_PP_VBUS_MV, 1); assert(rd(REG_PP_VBUS_MV)==9000);
    /* CM5 unpowered: I2C pins detached with input buffers off; connected afterwards */
    regs_start();
    assert(!pin_in[PIN_CPU_I2C_SDA] && !pin_in[PIN_CPU_I2C_SCL] && pin_fn[PIN_CPU_I2C_SDA]==-1 && pin_fn[PIN_CPU_I2C_SCL]==-1);
    regs_bus_connect(true);
    assert(pin_in[PIN_CPU_I2C_SDA] && pin_in[PIN_CPU_I2C_SCL] && pin_fn[PIN_CPU_I2C_SDA]==GPIO_FUNC_I2C && pin_fn[PIN_CPU_I2C_SCL]==GPIO_FUNC_I2C);
    regs_bus_connect(false);
    assert(!pin_in[PIN_CPU_I2C_SDA] && !pin_in[PIN_CPU_I2C_SCL]);

    /* --- Ocellus service of Linux --- */
    wr(REG_PP_TIME_LO, 0x1234); assert(!regs_events.time_written);
    wr(REG_PP_TIME_HI, 0x6789); assert(regs_events.time_written && regs_get(REG_PP_TIME_LO)==0x1234 && regs_get(REG_PP_TIME_HI)==0x6789);
    char t[33];
    uint16_t at=REG_PP_TEXT+TEXT_IP*TEXT_SLOT;
    send(at>>8); send(at&0xff); for(const char *p="192.168.1.20";;p++){ send((uint8_t)*p); if(!*p) break; } fin();
    regs_text(TEXT_IP*TEXT_SLOT, TEXT_SLOT, t); assert(!strcmp(t,"192.168.1.20"));
    send(at>>8); send(at&0xff); fin(); assert(req()=='1' && req()=='9' && req()=='2'); fin();
    at=REG_PP_TEXT+TEXT_SLOTS*TEXT_SLOT-2;             /* past the end: ignored */
    send(at>>8); send(at&0xff); for(int i=0;i<8;i++) send('x'); fin();
    regs_text((TEXT_SLOTS-1)*TEXT_SLOT, TEXT_SLOT, t); assert(t[TEXT_SLOT-1]==0);
    regs_set(REG_PP_ACTION, 3); assert(rd(REG_PP_ACTION)==3); wr(REG_PP_ACTION, 0); assert(regs_get(REG_PP_ACTION)==0);
    wr(REG_PP_ACTION_DONE, 0x0103); assert(regs_events.action_done && regs_get(REG_PP_ACTION_DONE)==0x0103);
    wr(REG_PP_NOTIFY, 1); wr(REG_PP_HOST_BEAT, 7); wr(REG_PP_CHARGE_LIMIT, 80);
    assert(regs_events.notify_written && regs_events.beat_written && regs_events.limit_written);
    regs_set(REG_PP_ACTION, 3); regs_host_reset(); assert(regs_get(REG_PP_ACTION)==0);
    regs_text(TEXT_IP*TEXT_SLOT, TEXT_SLOT, t); assert(!t[0]);

    puts("test_regs: OK (protocol compatible with the flipper-one-mcu regmap)");
    return 0;
}

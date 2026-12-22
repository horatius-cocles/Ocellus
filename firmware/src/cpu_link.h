/*
 * cpu_link.h - receives the framebuffer sent by the Linux driver "flipper-one-display"
 * (SPI mode 3, 258 x 144 bytes, 1 byte/pixel, 0 = black, 255 = white, 2 low bits ignored),
 * delimited by the FRAME_ACTIVE# line (low during the frame).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

void cpu_link_init(void);
/* Enables/disables reception (disabled when the CM5 is unpowered) */
void cpu_link_enable(bool en);
/* Call from the GPIO IRQ dispatcher for PIN_CPU_FRAME_ACT_N */
void cpu_link_gpio_irq(uint32_t events);

/* Consumer side (core 1): fetches the latest complete frame.
 * Returns NULL if there is nothing new. The pointer stays valid until the next call. */
const uint8_t *cpu_link_take_frame(void);
/* True if at least one frame was received since the CPU was powered on */
bool cpu_link_has_frame(void);
void cpu_link_forget_frame(void);

typedef struct { uint32_t frames_ok, frames_short, frames_overrun; } cpu_link_stats_t;
cpu_link_stats_t cpu_link_stats(void);

/* true (once) if a truncated frame was received since the last call */
bool cpu_link_take_resend(void);

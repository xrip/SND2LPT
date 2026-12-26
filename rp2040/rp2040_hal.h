/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_RP2040_HAL_H
#define SND2LPT_RP2040_HAL_H

#include <stdint.h>
#include "hardware/gpio.h"
#include "hardware/pio.h"

/* The PIO programs read D0..SELIN as one block of 12 pins. Keep this order. */
enum {
    PIN_LPT_DIR      = 0,  /* D0..D7 buffer direction: 0 = PC to RP2040. */
    PIN_LPT_D0       = 1,
    PIN_LPT_D7       = 8,
    PIN_LPT_STROBE   = 9,
    PIN_LPT_AUTOFEED = 10,
    PIN_LPT_INIT     = 11,
    PIN_LPT_SELIN    = 12,
    PIN_LPT_ERROR    = 13,
    PIN_LPT_ACK      = 14,
    PIN_LPT_BUSY     = 15,
    PIN_LPT_PE       = 16,
    PIN_LPT_SELECT   = 17,
    /* I2S and PWM share GP26 and GP27. Only one audio output is built. */
    PIN_PWM_L        = 26, /* PWM5_A: left RC filter output. */
    PIN_PWM_R        = 27, /* PWM5_B: right RC filter output. */
    PIN_I2S_DATA     = 26,
    PIN_I2S_BCLK     = 27,
    PIN_I2S_LRCLK    = 28,
    PIN_UNMUTE       = 29
};

/* Bits of an LPT level word. Bits 0..7 are D0..D7. */
#define LPT_STROBE   (1u << 8)
#define LPT_AUTOFEED (1u << 9)
#define LPT_INIT     (1u << 10)
#define LPT_SELIN    (1u << 11)
#define LPT_CONTROL  (LPT_STROBE | LPT_AUTOFEED | LPT_INIT | LPT_SELIN)
#define LPT_LEVELS   (0xFFu | LPT_CONTROL)

#define AUDIO_PIO     pio0
#define LPT_PIO       pio1
#define LPT_PIO_IRQ   PIO1_IRQ_0
#define LPT_PIO_FUNC  GPIO_FUNC_PIO1

enum { SM_I2S, SM_SAMPLE };                           /* AUDIO_PIO */
enum { SM_CAPTURE, SM_ACK, SM_BUSY_MIRROR, SM_PE_MIRROR }; /* LPT_PIO */

static inline uint32_t lpt_levels(void) {
    return (gpio_get_all() >> PIN_LPT_D0) & LPT_LEVELS;
}

void vox_hal_init(void);

/* The DMA plays a ring of 96 kHz stereo frames without CPU work. */
void     audio_reset(void);
uint32_t audio_space(void);
void     audio_put(int32_t left, int32_t right, uint32_t repeat);

#endif /* SND2LPT_RP2040_HAL_H */

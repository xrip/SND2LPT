/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_CONFIG_H
#define SND2LPT_CONFIG_H

#include <stdint.h>

/*
 * PY32F003F18P6TU (TSSOP20 Pinout1) LPT + Stereo PWM Pinout.
 * - PA0..PA7 (Pins 19,20,1..6): LPT D0..D7 (low byte of GPIOA->IDR).
 * - PA2/PA3 also act as UART1 TX/RX in BENCH=1 and ROM ISP.
 * - PF0  (Pin 16): LPT STROBE (EXTI0, DB25 pin 1).
 * - PF1  (Pin 17): LPT AUTOFEED (EXTI1, DB25 pin 14).
 * - PA12 (Pin 8) : LPT INIT (EXTI12, DB25 pin 16).
 * - PB7  (Pin 14): LPT SELIN (EXTI7 in DSS/FTL/SID/AY, DB25 pin 17).
 * - PA13 (Pin 10): LPT ACK output (DSS full / TND ready, DB25 pin 10).
 * - PA14 (Pin 11): LPT BUSY/PE output (Stereo D7 / FTL SELIN, DB25 pin 11 or 12).
 * - PB6  (Pin 13): Audio PWM Left (TIM1_CH3 AF1, 96 kHz PWM to RC filter).
 * - PB5  (Pin 12): Audio PWM Right (TIM3_CH2 AF1, 96 kHz PWM to RC filter).
 * - PF4  (Pin 15): J4 BOOT (link to +5 V during reset for UART ISP).
 * - PF2  (Pin 18): NRST.
 */

#ifndef SND2LPT_BENCH
#define SND2LPT_BENCH 0
#endif

/* 96 kHz PWM carrier at 48 MHz (ARR = 499).
 * - Covox, Stereo-On-1, FTL: 96 kHz (RCR = 0).
 * - DSS, TNDLPT, CMSLPT: 48 kHz (RCR = 1).
 * - OPL2LPT, SIDLPT (SSI-2001), AYLPT (Sound Master): 32 kHz (RCR = 2).
 * - S2P General MIDI: 24 kHz (RCR = 3, 12 kHz Nyquist, 24 voices).
 */
#define SND2LPT_PWM_CARRIER_HZ  96000u
#define SND2LPT_SYNTH_RATE_HZ   48000u

#define SND2LPT_CMD_FIFO_SIZE   256u  /* Power of two. */
#define SND2LPT_AUDIO_BUF_SIZE  128u  /* Stereo frames, power of two. */

typedef enum {
    VOX_DEV_COVOX  = 0,
    VOX_DEV_STEREO = 1,
    VOX_DEV_FTL    = 2,
    VOX_DEV_DSS    = 3,
    VOX_DEV_OPL2   = 4,
    VOX_DEV_TANDY  = 5,
    VOX_DEV_CMS    = 6,
    VOX_DEV_MIDI   = 7,
    VOX_DEV_SID    = 8,
    VOX_DEV_AY     = 9,
    VOX_DEV_COUNT  = 10
} vox_dev_id_t;

#ifndef SND2LPT_DEFAULT_DEV
#define SND2LPT_DEFAULT_DEV VOX_DEV_OPL2
#endif

#endif /* SND2LPT_CONFIG_H */

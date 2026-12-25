/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef CH32VOX_CONFIG_H
#define CH32VOX_CONFIG_H

#include <stdint.h>

/*
 * CH32V003F4P6 (TSSOP20, 48 MHz RV32EC, 16 KB Flash, 2 KB SRAM) LPT + Stereo PWM Pinout.
 * - PC0..PC7 (Pins 10..17): LPT D0..D7 (low byte of GPIOC->INDR).
 * - PD0 (Pin 8): LPT STROBE   (EXTI0, DB25 pin 1).
 * - PD2 (Pin 19): LPT AUTOFEED (EXTI2, DB25 pin 14).
 * - PD3 (Pin 20): LPT INIT     (EXTI3, DB25 pin 16).
 * - PD4 (Pin 1) : LPT SELIN    (EXTI4, DB25 pin 17).
 * - PD6 (Pin 3) : Audio PWM Left  (TIM2_CH3 full remap, 96 kHz PWM to RC filter).
 * - PD5 (Pin 2) : Audio PWM Right (TIM2_CH4 full remap, 96 kHz PWM to RC filter).
 * - PA1 (Pin 5) : LPT ACK output  (DSS full / TND ready, DB25 pin 10).
 * - PA2 (Pin 6) : Mode button to GND (internal pull-up, tap = next mode).
 * - PD7 (Pin 4) : NRST. VSS = pin 7. VDD = pin 9.
 * - PD1 (Pin 18): SWIO (kept active for WCH-LinkE).
 */

/* Select edition via CMake: CH32VOX_EDITION_PSG, CH32VOX_EDITION_OPL2, or CH32VOX_EDITION_MIDI. */
#if !defined(CH32VOX_EDITION_PSG) && !defined(CH32VOX_EDITION_OPL2) && !defined(CH32VOX_EDITION_MIDI)
#define CH32VOX_EDITION_PSG 1
#endif

#define PY32VOX_PWM_CARRIER_HZ  96000u
#define PY32VOX_SYNTH_RATE_HZ   48000u

#if defined(CH32VOX_EDITION_OPL2) || defined(CH32VOX_EDITION_MIDI)
#define PY32VOX_CMD_FIFO_SIZE   64u   /* Power of two (128 B) to preserve stack headroom. */
#else
#define PY32VOX_CMD_FIFO_SIZE   128u  /* Power of two (256 B). */
#endif
#define PY32VOX_AUDIO_BUF_SIZE  64u   /* 64 frames (128 B mono OPL2, 256 B stereo PSG/MIDI). */

/* Keep exact PCVX.COM / PY32VOX.COM mode IDs so DOS tools work unchanged. */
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

#if defined(CH32VOX_EDITION_OPL2)
#define CH32VOX_DEFAULT_DEV VOX_DEV_OPL2
#elif defined(CH32VOX_EDITION_MIDI)
#define CH32VOX_DEFAULT_DEV VOX_DEV_MIDI
#else
#define CH32VOX_DEFAULT_DEV VOX_DEV_TANDY
#endif

#endif /* CH32VOX_CONFIG_H */

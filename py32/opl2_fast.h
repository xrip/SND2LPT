/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32VOX_OPL2_FAST_H
#define PY32VOX_OPL2_FAST_H

#include <stdint.h>

/*
 * Block-rendered integer YM3812 (OPL2) synthesizer at 32 kHz for 48 MHz Cortex-M0+.
 * Steps envelopes and LFOs once per 16-sample block (2 kHz) and renders FM/additive
 * operators via Thumb-1 .ramfunc kernels.
 */

#define OPL2F_BLOCK_SAMPLES 16u

enum {
    OPL2F_EG_OFF     = 0,
    OPL2F_EG_ATTACK  = 1,
    OPL2F_EG_DECAY   = 2,
    OPL2F_EG_SUSTAIN = 3,
    OPL2F_EG_RELEASE = 4
};

typedef struct {
#ifndef OPL2_COMPACT_TABLES
    const uint16_t *wf_ptr; /* Pointer into logsin_wf[wf] (1024 entries)           */
#endif
    uint32_t phase;         /* 19-bit phase accumulator                            */
    uint32_t phase_inc;     /* Pitch-scaled phase increment per sample             */
    uint32_t eg_val;        /* 9.11 fixed-point attenuation [0 .. 511<<11]         */
    uint32_t atk_step;      /* Attack step per 16-sample block                     */
    uint32_t dec_step;      /* Decay step per 16-sample block                      */
    uint32_t rel_step;      /* Release step per 16-sample block                    */
#ifndef OPL2_COMPACT_TABLES
    uint32_t sl_val;        /* Sustain threshold in 9.11 fixed-point               */
#endif
    uint16_t tl_ksl;        /* Precomputed (tl << 2) + ksl_atten                   */
    int16_t  out;           /* Current operator output                             */
    int16_t  prout;         /* Previous operator output (for feedback)             */
    uint8_t  eg_state;      /* OPL2F_EG_*                                          */
    uint8_t  key;           /* Bit 0: melodic key-on, Bit 1: rhythm key-on         */
    uint8_t  am;            /* Tremolo enable                                      */
    uint8_t  vib;           /* Vibrato enable                                      */
    uint8_t  sustain;       /* 1 = hold at sustain level while key-on              */
    uint8_t  ksr;           /* Key scale rate enable                               */
    uint8_t  mult;          /* Frequency multiplier index 0..15                    */
    uint8_t  ksl;           /* Key scale level 0..3                                */
    uint8_t  tl;            /* Total level 0..63                                   */
    uint8_t  ar;            /* Attack rate 0..15                                   */
    uint8_t  dr;            /* Decay rate 0..15                                    */
    uint8_t  rr;            /* Release rate 0..15                                  */
#ifdef OPL2_COMPACT_TABLES
    uint8_t  wf;            /* Waveform index 0..3 (quarter-wave lookup)           */
    uint8_t  sl;            /* Sustain level 0..31 (sl_val = sl << 15)             */
#endif
} opl2f_op_t;

typedef struct {
    opl2f_op_t op[2];       /* op[0] = modulator, op[1] = carrier                  */
    uint16_t   fnum;
    uint8_t    block;
    uint8_t    fb;          /* Feedback 0..7 (0 = off, else shift = 9 - fb)        */
    uint8_t    con;         /* 0 = FM (mod->car), 1 = additive (mod+car)           */
    uint8_t    ksv;         /* Cached key scale value                              */
} opl2f_ch_t;

typedef struct {
    opl2f_ch_t ch[9];
    uint32_t   noise;       /* 23-bit YM3812 LFSR (clocked only in rhythm mode)    */
    uint16_t   active_mask; /* Bit c = 1 when channel c has active sound           */
    uint16_t   trem_acc;    /* Fractional accumulator for exact 3.70 Hz tremolo    */
    uint16_t   vib_acc;     /* Fractional accumulator for exact 6.07 Hz vibrato    */
    uint8_t    trem_pos;    /* 0..209 triangle LFO position                        */
    uint8_t    trem_val;    /* Current tremolo attenuation                         */
    uint8_t    trem_shift;  /* 4 = 1 dB, 2 = 4.8 dB                                */
    uint8_t    vib_pos;     /* 0..7 vibrato phase                                  */
    uint8_t    vib_shift;   /* 1 = 7 cent, 0 = 14 cent                             */
    uint8_t    nts;         /* Note select bit (0x08 bit 6)                        */
    uint8_t    wfe;         /* Waveform enable (0x01 bit 5)                        */
    uint8_t    rhy;         /* Rhythm register (0xBD)                              */
} opl2_fast_t;

void opl2_fast_reset(opl2_fast_t *chip);
void opl2_fast_write(opl2_fast_t *chip, uint8_t reg, uint8_t val);
void opl2_fast_render16(opl2_fast_t *chip, int16_t out[OPL2F_BLOCK_SAMPLES]);

#endif /* PY32VOX_OPL2_FAST_H */

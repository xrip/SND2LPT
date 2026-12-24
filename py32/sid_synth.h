/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32VOX_SID_SYNTH_H
#define PY32VOX_SID_SYNTH_H

#include <stdint.h>

/* Innovation SSI-2001 (MOS 6581 SID) synthesizer at 32 kHz (894,886 Hz clock). */

#define SID_CLOCK_HZ     894886u
#define SID_SAMPLE_RATE  32000u

typedef struct {
    uint32_t phase;       /* Left-aligned 24-bit phase in bits 31..8. */
    uint32_t phase_inc;   /* Per-sample phase step in bits 31..8. */
    uint32_t lfsr;        /* 23-bit MOS 6581 noise shift register. */
    uint16_t pw;          /* 12-bit pulse width (0..4095). */
    uint16_t rate_cnt;    /* ADSR rate cycle accumulator. */
    uint8_t  ctrl;        /* Control register (wave, test, ring, sync, gate). */
    uint8_t  env;         /* Current 8-bit ADSR level (0..255). */
    uint8_t  env_state;   /* 0=attack, 1=decay, 2=release. */
    uint8_t  exp_cnt;     /* Exponential decay prescaler counter. */
    uint8_t  atk_rate;    /* Attack rate nibble (0..15). */
    uint8_t  dec_rate;    /* Decay rate nibble (0..15). */
    uint8_t  sus_level;   /* Sustain level (0x00..0xFF, duplicated nibble). */
    uint8_t  rel_rate;    /* Release rate nibble (0..15). */
    uint16_t last_out12;  /* Last 12-bit waveform sample (held when wave=0). */
    uint16_t noise_out12; /* Cached 12-bit noise DAC output (updated on LFSR tick). */
    uint16_t rate_per;    /* Cached ADSR rate period (0 when envelope is idle). */
    uint8_t  exp_per;     /* Cached exponential decay prescaler period. */
    uint8_t  _pad;
} sid_voice_t;

typedef struct {
    int32_t  lp;          /* SVF low-pass state. */
    int32_t  bp;          /* SVF band-pass state. */
    uint16_t f_q14;       /* 64 kHz 2x-oversampled cutoff coefficient in Q14. */
    uint16_t damp_q12;    /* Damping factor in Q12 (4096 down to 580). */
} sid_filter_t;

typedef struct {
    sid_voice_t  voice[3];
    sid_filter_t flt;
    uint32_t     tick_frac;
    int32_t      dc_state;
    uint8_t      regs[32];
    uint8_t      reg_addr;
    uint8_t      flt_route;   /* Bits 0..2: route voice 0..2 to filter. */
    uint8_t      flt_mode;    /* Bits 4..6: LP/BP/HP, bit 7: voice 3 off. */
    uint8_t      master_vol;  /* Bits 0..3: master volume (0..15). */
} sid_synth_t;

void    sid_synth_reset(sid_synth_t *s);
void    sid_synth_write(sid_synth_t *s, uint8_t reg, uint8_t val);
int16_t sid_synth_sample(sid_synth_t *s);

#endif /* PY32VOX_SID_SYNTH_H */

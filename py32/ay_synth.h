/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32VOX_AY_SYNTH_H
#define PY32VOX_AY_SYNTH_H

#include <stdint.h>

/* Dual AY8930 (Covox Sound Master + Dual AY-3-8910) stereo synthesizer at 32 kHz. */

#define AY_CLOCK_HZ     1789773u
#define AY_SAMPLE_RATE  32000u

typedef struct {
    uint32_t count;
    uint16_t period;
    uint8_t  duty_pos;
    uint8_t  output;
    uint8_t  duty;
    uint8_t  _pad;
    uint16_t reciprocal;
} ay_tone_t;

typedef struct {
    uint32_t count;
    uint16_t period;
    int8_t   step;
    uint8_t  vol;
    uint8_t  hold;
    uint8_t  alt;
    uint8_t  attack;
    uint8_t  holding;
} ay_env_t;

typedef struct {
    ay_tone_t tone[3];
    ay_env_t  env[3];
    uint32_t  rng;
    uint8_t   regs[32];
    uint16_t  noise_cnt;
    uint8_t   index;
    uint8_t   mode;
    uint8_t   active;
    uint8_t   noise_out;
    uint8_t   noise_val;
    uint8_t   noise_pre;
    uint8_t   pan_l[3];
    uint8_t   pan_r[3];
    uint32_t  mix[3];
    uint32_t  waveform[3];
} ay8930_chip_t;

typedef struct {
    ay8930_chip_t chip[2];
    uint32_t      tick_frac;
    int32_t       dc_l;
    int32_t       dc_r;
    uint8_t       pcm_sample;
} ay_synth_t;

void ay_synth_reset(ay_synth_t *s);
void ay_synth_write(ay_synth_t *s, uint8_t chip_idx, uint8_t is_data, uint8_t val);
void ay_synth_write_dac(ay_synth_t *s, uint8_t sample);
void ay_synth_sample(ay_synth_t *s, int16_t *out_l, int16_t *out_r);

#endif /* PY32VOX_AY_SYNTH_H */

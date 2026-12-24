/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32VOX_SQUARE_SYNTH_H
#define PY32VOX_SQUARE_SYNTH_H

#include <stdint.h>

/* Pure-C integer Tandy SN76489 (NCR8496) and CMS 2x SAA1099 synthesizers at 48 kHz. */

typedef struct {
    int16_t volume;
    uint16_t rawfreq;
    uint32_t step;
    uint32_t pos;
} tandy_voice_t;

typedef struct {
    uint8_t last_reg;
    uint8_t noise_control;
    uint16_t prng;
    tandy_voice_t voice[4];
} tandy_synth_t;

typedef struct {
    uint32_t lr_half;
    uint32_t step;
    uint32_t pos;
    uint8_t octave;
    uint8_t frequency;
    uint8_t mix;
    uint8_t out_lut;
} saa_voice_t;

typedef struct {
    uint8_t frequency;
    uint32_t step;
    uint32_t pos;
    uint32_t prng;
} saa_noise_t;

typedef struct {
    uint32_t frac;
    uint8_t type;
    uint8_t step;
    uint8_t vol_reg;
} saa_env_t;

typedef struct {
    uint8_t enable;
    uint8_t sync;
    saa_voice_t voice[6];
    saa_noise_t noise[2];
    saa_env_t env[2];
} saa1099_t;

typedef struct {
    uint8_t addr[2];
    saa1099_t chip[2];
} cms_synth_t;

void tandy_synth_reset(tandy_synth_t *s);
void tandy_synth_write(tandy_synth_t *s, uint8_t data);
int16_t tandy_synth_sample(tandy_synth_t *s);

void cms_synth_reset(cms_synth_t *c);
void cms_synth_write(cms_synth_t *c, uint8_t chip_idx, uint8_t is_addr, uint8_t data);
void cms_synth_sample(cms_synth_t *c, int16_t *out_l, int16_t *out_r);

#endif /* PY32VOX_SQUARE_SYNTH_H */

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_OPL3_FAST_H
#define SND2LPT_OPL3_FAST_H

#include "opl2_fast.h"

typedef struct {
    opl2_fast_t bank[2];
    uint16_t address;
    uint8_t stereo;
    uint8_t pairs;
    uint8_t route[2][9];
} opl3_fast_t;

void opl3_init_waves(void);
void opl3_fast_reset(opl3_fast_t *chip);
void opl3_fast_write(opl3_fast_t *chip, uint16_t reg, uint8_t value);
void opl3_fast_render16(opl3_fast_t *chip, int16_t *left, int16_t *right);

#endif

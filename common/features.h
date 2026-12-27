/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_FEATURES_H
#define SND2LPT_FEATURES_H

#include <stdint.h>

/* Bits 0..12 select modes. The tags reject a static or floating ACK line. */
#define S2L_MODE_BITS    0x1FFFu
#define S2L_CHIP_TAG     0xA000u
#define S2L_IMAGE_TAG    0x4000u
#define S2L_QUERY        0x9Fu
#define S2L_INVERT       0x20u
#define S2L_FEATURES(chip, image) (((uint32_t)(S2L_CHIP_TAG | (chip)) << 16) | S2L_IMAGE_TAG | (image))

#endif

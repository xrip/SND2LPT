/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_RP2040_LPT_FLASH_H
#define SND2LPT_RP2040_LPT_FLASH_H

#include <stdint.h>

/* The updater owns the port and its buffer until the application resumes. */
enum { LPT_IMAGE_KB = 64 };
typedef union {
    uint8_t image[LPT_IMAGE_KB * 1024];
    uint16_t words[LPT_IMAGE_KB * 512];
} lpt_input_t;
extern lpt_input_t lpt_input;

/* Restart after GO or a partial bank write. Other failures leave the application intact. */
void lpt_flash(void);

#endif /* SND2LPT_RP2040_LPT_FLASH_H */

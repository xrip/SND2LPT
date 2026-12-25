/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef CH32VOX_HAL_H
#define CH32VOX_HAL_H

#include <stdint.h>
#include "ch32v003_regs.h"
#include "ch32vox_config.h"

static inline uint8_t lpt_read_data(void) {
    return (uint8_t)(CH32_GPIOC->INDR & 0xFFu);
}
static inline uint32_t lpt_read_strobe(void) {
    return (CH32_GPIOD->INDR >> 0) & 1u;
}

/* LPT ACK output on PA1 (atomic BSHR). */
static inline void lpt_set_ack(uint32_t high) {
    CH32_GPIOA->BSHR = high ? (1u << 1) : (1u << (1u + 16u));
}

/* Mode button on PA2 (active LOW against internal pull-up). */
static inline uint32_t vox_button_pressed(void) {
    return ((CH32_GPIOA->INDR >> 2) & 1u) ^ 1u;
}

void vox_hal_init(void);

/* Configure TIM1 update IRQ divider (0 = 96 kHz, 1 = 48 kHz, 2 = 32 kHz, 3 = 24 kHz). */
void vox_pwm_set_irq_div(uint8_t rcr);

void vox_exti_disable_all(void);
void vox_exti_enable_line(uint8_t line, uint8_t port_code, uint8_t rising, uint8_t falling);

void vox_delay_us(uint16_t us);

#endif /* CH32VOX_HAL_H */

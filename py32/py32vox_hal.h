/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32VOX_HAL_H
#define PY32VOX_HAL_H

#include <stdint.h>
#include "py32f003_regs.h"
#include "py32vox_config.h"

/* LPT input helpers (1-cycle port reads). */
static inline uint8_t lpt_read_data(void) {
    return (uint8_t)(PY32_GPIOA->IDR & 0xFFu);
}
static inline uint32_t lpt_read_strobe(void) {
    return (PY32_GPIOF->IDR >> 0) & 1u;
}
static inline uint32_t lpt_read_autofeed(void) {
    return (PY32_GPIOF->IDR >> 1) & 1u;
}
static inline uint32_t lpt_read_init(void) {
    return (PY32_GPIOA->IDR >> 12) & 1u;
}
static inline uint32_t lpt_read_selin(void) {
    return (PY32_GPIOB->IDR >> 7) & 1u;
}

/* LPT status output helpers (atomic BSRR). */
static inline void lpt_set_ack(uint32_t high) {
    PY32_GPIOA->BSRR = high ? (1u << 13) : (1u << (13u + 16u));
}
static inline void lpt_set_busy(uint32_t high) {
    PY32_GPIOA->BSRR = high ? (1u << 14) : (1u << (14u + 16u));
}

/* Mode button on PF4 (active HIGH against internal pull-down). */
static inline uint32_t vox_button_pressed(void) {
    return (PY32_GPIOF->IDR >> 4) & 1u;
}

void vox_hal_init(void);
uint32_t vox_sysclk_hz(void);

/* Configure TIM1/TIM3 stereo PWM carrier (96 kHz) and TIM1 update IRQ rate (96/48/32 kHz). */
extern uint16_t g_vox_pwm_arr;
void vox_pwm_set_irq_div(uint8_t rcr);

/* Configure EXTI lines for the active device mode. Disable all LPT EXTI lines first. */
void vox_exti_disable_all(void);
void vox_exti_enable_line(uint8_t line, uint8_t port_code, uint8_t rising, uint8_t falling);

/* Free-running 48 MHz 16-bit cycle timer (TIM14) for benchmarks and short delays. */
static inline uint16_t vox_cycles_now(void) {
    return (uint16_t)PY32_TIM14->CNT;
}
void vox_delay_us(uint16_t us);

/* Optional UART console and ISP reboot (enabled only when PY32VOX_BENCH == 1). */
#if PY32VOX_BENCH
void vox_reboot_to_boot(void);
void uart_init(void);
void uart_putc(uint8_t ch);
void uart_puts(const char *s);
void uart_put_u32(uint32_t v);
int32_t uart_getc_nonblock(void);
void uart_flush_tx(void);
#endif

#endif /* PY32VOX_HAL_H */

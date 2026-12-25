/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stddef.h>
#include <stdint.h>
#include "ch32vox_hal.h"

/* Bare-metal memset for -nostdlib synth resets. */
void *memset(void *dst, int c, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    uint8_t v = (uint8_t)c;
    while (n--) {
        *p++ = v;
    }
    return dst;
}

static void clock_init_48m(void) {
    /* CH32V003 requires 1 Flash wait state above 24 MHz. */
    CH32_FLASH->ACTLR = (CH32_FLASH->ACTLR & ~3u) | 1u;

    /* Enable 24 MHz HSI and wait for ready. */
    CH32_RCC->CTLR |= 1u;
    while ((CH32_RCC->CTLR & (1u << 1)) == 0u) {
    }

    /* HPRE = /1, PLLSRC = HSI (24 MHz x 2 = 48 MHz). */
    CH32_RCC->CFGR0 &= ~((0xFu << 4) | (1u << 16));

    /* Enable PLL and wait for lock. */
    CH32_RCC->CTLR |= (1u << 24);
    while ((CH32_RCC->CTLR & (1u << 25)) == 0u) {
    }

    /* Switch SYSCLK to PLL and wait for SWS = 2. */
    CH32_RCC->CFGR0 = (CH32_RCC->CFGR0 & ~3u) | 2u;
    while (((CH32_RCC->CFGR0 >> 2) & 3u) != 2u) {
    }
}

static void gpio_set_cfg(ch32_gpio_t *port, uint32_t pin, uint32_t cfg) {
    uint32_t sh = pin * 4u;
    port->CFGLR = (port->CFGLR & ~(0xFu << sh)) | (cfg << sh);
}

void vox_exti_disable_all(void) {
    CH32_EXTI->INTENR = 0u;
    CH32_EXTI->RTENR = 0u;
    CH32_EXTI->FTENR = 0u;
    CH32_EXTI->INTFR = 0x3FFu;
    pfic_clear_pending(CH32_IRQ_EXTI7_0);
}

void vox_exti_enable_line(uint8_t line, uint8_t port_code, uint8_t rising, uint8_t falling) {
    uint32_t sh = (uint32_t)line * 2u;
    CH32_AFIO->EXTICR = (CH32_AFIO->EXTICR & ~(3u << sh)) | ((uint32_t)(port_code & 3u) << sh);

    uint32_t mask = 1u << line;
    if (rising) {
        CH32_EXTI->RTENR |= mask;
    } else {
        CH32_EXTI->RTENR &= ~mask;
    }
    if (falling) {
        CH32_EXTI->FTENR |= mask;
    } else {
        CH32_EXTI->FTENR &= ~mask;
    }
    CH32_EXTI->INTFR = mask;
    CH32_EXTI->INTENR |= mask;
}

void vox_pwm_set_irq_div(uint8_t rcr) {
    CH32_TIM1->DMAINTENR &= ~1u;
    CH32_TIM1->RPTCR = rcr;
    CH32_TIM1->SWEVGR = 1u;
    CH32_TIM1->INTFR = 0u;
    CH32_TIM1->DMAINTENR |= 1u;
}

void vox_delay_us(uint16_t us) {
    uint32_t start = CH32_STK->CNT;
    /* Multiply by 48 without hardware MUL: (us << 5) + (us << 4). */
    uint32_t wait = ((uint32_t)us << 5) + ((uint32_t)us << 4);
    while ((uint32_t)(CH32_STK->CNT - start) < wait) {
    }
}

void vox_hal_init(void) {
    clock_init_48m();

    /* Free-running 32-bit up-counter on SysTick at HCLK (48 MHz), no IRQ. */
    CH32_STK->CTLR = 0u;
    CH32_STK->CNT = 0u;
    CH32_STK->CTLR = (1u << 2) | 1u; /* STCLK = HCLK, STE = 1 */

    CH32_RCC->APB2PCENR |= CH32_RCC_AFIOEN | CH32_RCC_IOPAEN | CH32_RCC_IOPCEN |
                           CH32_RCC_IOPDEN | CH32_RCC_TIM1EN;
    CH32_RCC->APB1PCENR |= CH32_RCC_TIM2EN;

    /* TIM2 full remap (TIM2_RM = 11): CH3 = PD6 (Left), CH4 = PD5 (Right). Keep PA1/PA2 & SWIO. */
    CH32_AFIO->PCFR1 = (CH32_AFIO->PCFR1 & ~(3u << 8)) | (3u << 8);

    /* LPT D0..D7 on PC0..PC7 as floating inputs (0x4). */
    CH32_GPIOC->CFGLR = 0x44444444u;

    /* LPT control inputs on PD0 (STROBE), PD2 (AUTOFEED), PD3 (INIT), PD4 (SELIN) with pull-up. */
    gpio_set_cfg(CH32_GPIOD, 0u, 0x8u);
    gpio_set_cfg(CH32_GPIOD, 2u, 0x8u);
    gpio_set_cfg(CH32_GPIOD, 3u, 0x8u);
    gpio_set_cfg(CH32_GPIOD, 4u, 0x8u);
    CH32_GPIOD->BSHR = (1u << 0) | (1u << 2) | (1u << 3) | (1u << 4);

    /* Stereo PWM outputs: PD6 = TIM2_CH3 (Left), PD5 = TIM2_CH4 (Right), AF PP 50 MHz (0xB). */
    gpio_set_cfg(CH32_GPIOD, 6u, 0xBu);
    gpio_set_cfg(CH32_GPIOD, 5u, 0xBu);

    /* LPT ACK output on PA1 (PP 50 MHz, default LOW) and Mode button on PA2 (pull-up). */
    gpio_set_cfg(CH32_GPIOA, 1u, 0x3u);
    lpt_set_ack(0u);
    gpio_set_cfg(CH32_GPIOA, 2u, 0x8u);
    CH32_GPIOA->BSHR = (1u << 2);

    /* TIM2: 96 kHz stereo PWM carrier (48 MHz / 500, ARR = 499). CH1 is compare-only for Tandy ACK. */
    CH32_TIM2->CTLR1 = 0u;
    CH32_TIM2->PSC = 0u;
    CH32_TIM2->ATRLR = 499u;
    CH32_TIM2->CH3CVR = 250u;
    CH32_TIM2->CH4CVR = 250u;
    CH32_TIM2->CHCTLR1 = 0u;
    CH32_TIM2->CHCTLR2 = (6u << 4) | (1u << 3) | (6u << 12) | (1u << 11); /* PWM1 + preload */
    CH32_TIM2->CCER = (1u << 8) | (1u << 12); /* CC3E | CC4E */
    CH32_TIM2->SWEVGR = 1u;
    CH32_TIM2->INTFR = 0u;
    CH32_TIM2->DMAINTENR = 0u;

    /* TIM1: 96 kHz base tick with RPTCR for exact 96 / 48 / 32 / 24 kHz audio sample IRQ. */
    CH32_TIM1->CTLR1 = 0u;
    CH32_TIM1->PSC = 0u;
    CH32_TIM1->ATRLR = 499u;
    CH32_TIM1->RPTCR = 1u;
    CH32_TIM1->SWEVGR = 1u;
    CH32_TIM1->INTFR = 0u;

    /* Start TIM1 and TIM2 back-to-back. */
    CH32_TIM1->CNT = 0u;
    CH32_TIM2->CNT = 0u;
    CH32_TIM2->CTLR1 = (1u << 7) | 1u;
    CH32_TIM1->CTLR1 = (1u << 7) | 1u;

    /* Priorities: EXTI7_0 & TIM2 (Tandy ACK) highest, TIM1_UP next. */
    pfic_set_priority(CH32_IRQ_EXTI7_0, 0x00u);
    pfic_set_priority(CH32_IRQ_TIM2,    0x00u);
    pfic_set_priority(CH32_IRQ_TIM1_UP, 0x40u);

    vox_exti_disable_all();
    pfic_enable_irq(CH32_IRQ_EXTI7_0);
    pfic_enable_irq(CH32_IRQ_TIM1_UP);
    pfic_enable_irq(CH32_IRQ_TIM2);
    CH32_TIM1->DMAINTENR = 1u;
}

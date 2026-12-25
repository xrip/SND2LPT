/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stddef.h>
#include <stdint.h>
#include "py32_hal.h"

static uint8_t g_sysclk_mhz = 24u;
uint16_t g_vox_pwm_arr = 499u;

/* Bare-metal memset for -nostdlib synth resets. */
void *memset(void *dst, int c, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    uint8_t v = (uint8_t)c;
    while (n--) {
        *p++ = v;
    }
    return dst;
}

#if SND2LPT_BENCH
uint32_t vox_sysclk_hz(void) {
    return (uint32_t)g_sysclk_mhz * 1000000u;
}
#endif

static void clock_init_48m(void) {
    /* Select 24 MHz HSI (HSI_FS = 4) and apply 13-bit factory trim from 0x1FFF0F10. */
    uint32_t hsi24_trim = *(volatile const uint32_t *)0x1FFF0F10u;
    PY32_RCC->ICSCR = (PY32_RCC->ICSCR & ~0x0000FFFFu) | (0x4u << 13) | (hsi24_trim & 0x1FFFu);
    for (uint32_t t = 0; t < 200000u && (PY32_RCC->CR & (1u << 10)) == 0u; ++t) {
    }
    g_sysclk_mhz = 24u;

    /* Enable 48 MHz PLL (24 MHz HSI x 2) with 1 Flash wait state. */
    PY32_FLASH->ACR = 1u;
    PY32_RCC->PLLCFGR = 0u;
    PY32_RCC->CR |= (1u << 24);
    uint32_t locked = 0u;
    for (uint32_t t = 0; t < 200000u; ++t) {
        if ((PY32_RCC->CR & (1u << 25)) != 0u) {
            locked = 1u;
            break;
        }
    }
    if (locked) {
        PY32_RCC->CFGR = (PY32_RCC->CFGR & ~0x7u) | 0x2u;
        for (uint32_t t = 0; t < 200000u; ++t) {
            if (((PY32_RCC->CFGR >> 3) & 0x7u) == 0x2u) {
                g_sysclk_mhz = 48u;
                return;
            }
        }
    }
    PY32_RCC->CR &= ~(1u << 24);
    PY32_FLASH->ACR = 0u;
}

static void gpio_set_input(py32_gpio_t *port, uint32_t pin, uint32_t pupd) {
    uint32_t sh = pin * 2u;
    port->MODER = (port->MODER & ~(3u << sh));
    port->PUPDR = (port->PUPDR & ~(3u << sh)) | (pupd << sh);
}

static void gpio_set_output(py32_gpio_t *port, uint32_t pin) {
    uint32_t sh = pin * 2u;
    port->MODER   = (port->MODER   & ~(3u << sh)) | (1u << sh);
    port->OTYPER &= ~(1u << pin);
    port->OSPEEDR = (port->OSPEEDR & ~(3u << sh)) | (3u << sh);
    port->PUPDR  &= ~(3u << sh);
}

static void gpio_set_af_low(py32_gpio_t *port, uint32_t pin, uint32_t af) {
    uint32_t sh = pin * 2u;
    uint32_t ash = pin * 4u;
    port->MODER   = (port->MODER   & ~(3u << sh)) | (2u << sh);
    port->OTYPER &= ~(1u << pin);
    port->OSPEEDR = (port->OSPEEDR & ~(3u << sh)) | (3u << sh);
    port->PUPDR  &= ~(3u << sh);
    port->AFRL    = (port->AFRL    & ~(0xFu << ash)) | (af << ash);
}

void vox_exti_disable_all(void) {
    PY32_EXTI->IMR = 0u;
    PY32_EXTI->RTSR = 0u;
    PY32_EXTI->FTSR = 0u;
    PY32_EXTI->PR = 0xFFFFu;
    PY32_NVIC_ICPR = (1u << PY32_IRQ_EXTI0_1) | (1u << PY32_IRQ_EXTI4_15);
}

void vox_exti_enable_line(uint8_t line, uint8_t port_code, uint8_t rising, uint8_t falling) {
    if (line <= 8u) {
        uint32_t reg_idx = line >> 2;
        uint32_t bit_pos = (line & 3u) * 8u;
        PY32_EXTI->EXTICR[reg_idx] =
            (PY32_EXTI->EXTICR[reg_idx] & ~(0x3u << bit_pos)) |
            ((uint32_t)(port_code & 0x3u) << bit_pos);
    }
    uint32_t mask = 1u << line;
    if (rising) {
        PY32_EXTI->RTSR |= mask;
    } else {
        PY32_EXTI->RTSR &= ~mask;
    }
    if (falling) {
        PY32_EXTI->FTSR |= mask;
    } else {
        PY32_EXTI->FTSR &= ~mask;
    }
    PY32_EXTI->PR = mask;
    PY32_EXTI->IMR |= mask;
}

void vox_pwm_set_irq_div(uint8_t rcr) {
    PY32_TIM1->DIER &= ~1u;
    PY32_TIM1->RCR = rcr;
    PY32_TIM1->EGR = 1u;
    PY32_TIM1->SR = 0u;
    PY32_TIM1->DIER |= 1u;
}

void vox_delay_us(uint16_t us) {
    uint16_t start = (uint16_t)PY32_TIM14->CNT;
    uint16_t wait = (uint16_t)(us * g_sysclk_mhz);
    while ((uint16_t)((uint16_t)PY32_TIM14->CNT - start) < wait) {
    }
}

void vox_hal_init(void) {
    clock_init_48m();

    /* Free-running core clock for debounce. SysTick interrupts stay off. */
    PY32_SYST_RVR = 0xFFFFFFu;
    PY32_SYST_CVR = 0u;
    PY32_SYST_CSR = 5u;

    PY32_RCC->IOPENR  |= PY32_RCC_GPIOAEN | PY32_RCC_GPIOBEN | PY32_RCC_GPIOFEN;
    PY32_RCC->APBENR1 |= PY32_RCC_TIM3EN;
    PY32_RCC->APBENR2 |= PY32_RCC_TIM1EN | PY32_RCC_TIM14EN;

    /* LPT D0..D7 on PA0..PA7 as floating inputs (5 V safe when powered at 5 V). */
    for (uint32_t pin = 0u; pin < 8u; ++pin) {
        gpio_set_input(PY32_GPIOA, pin, 0u);
    }
    /* LPT control inputs with pull-up so unconnected pins idle HIGH cleanly. */
    gpio_set_input(PY32_GPIOF, 0u, 1u);  /* STROBE   */
    gpio_set_input(PY32_GPIOF, 1u, 1u);  /* AUTOFEED */
    gpio_set_input(PY32_GPIOA, 12u, 1u); /* INIT     */
    gpio_set_input(PY32_GPIOB, 7u, 1u);  /* SELIN    */

    /* Mode button on PF4 with pull-down (matches BOOT0 idle state). */
    gpio_set_input(PY32_GPIOF, 4u, 2u);

    /* LPT status outputs: ACK (PA13) and BUSY/PE (PA14), default LOW. */
    gpio_set_output(PY32_GPIOA, 13u);
    gpio_set_output(PY32_GPIOA, 14u);
    lpt_set_ack(0u);
    lpt_set_busy(0u);

    /* Stereo PWM outputs: PB6 = TIM1_CH3 (AF1, Left), PB5 = TIM3_CH2 (AF1, Right). */
    gpio_set_af_low(PY32_GPIOB, 6u, 1u);
    gpio_set_af_low(PY32_GPIOB, 5u, 1u);

    /* Free-running 16-bit cycle counter on TIM14 (48 MHz, 1 tick = 20.83 ns). */
    PY32_TIM14->CR1 = 0u;
    PY32_TIM14->DIER = 0u;
    PY32_TIM14->CCMR1 = 0u;
    PY32_TIM14->PSC = 0u;
    PY32_TIM14->ARR = 0xFFFFu;
    PY32_TIM14->EGR = 1u;
    PY32_TIM14->CR1 = 1u;

    /* 96 kHz stereo PWM: ARR = 499 at 48 MHz (249 at 24 MHz fallback). */
    g_vox_pwm_arr = (uint16_t)(((uint32_t)g_sysclk_mhz * 1000000u / SND2LPT_PWM_CARRIER_HZ) - 1u);
    uint16_t mid = (uint16_t)(g_vox_pwm_arr >> 1);

    PY32_TIM1->CR1 = 0u;
    PY32_TIM1->PSC = 0u;
    PY32_TIM1->ARR = g_vox_pwm_arr;
    PY32_TIM1->RCR = 1u;
    PY32_TIM1->CCR3 = mid;
    PY32_TIM1->CCMR2 = (6u << 4) | (1u << 3); /* OC3M = PWM1, OC3PE = 1 */
    PY32_TIM1->CCER  = (1u << 8);             /* CC3E */
    PY32_TIM1->BDTR  = (1u << 15);            /* MOE  */
    PY32_TIM1->EGR   = 1u;
    PY32_TIM1->SR    = 0u;

    PY32_TIM3->CR1 = 0u;
    PY32_TIM3->PSC = 0u;
    PY32_TIM3->ARR = g_vox_pwm_arr;
    PY32_TIM3->CCR2 = mid;
    PY32_TIM3->CCMR1 = (6u << 12) | (1u << 11); /* OC2M = PWM1, OC2PE = 1 */
    PY32_TIM3->CCER  = (1u << 4);               /* CC2E */
    PY32_TIM3->EGR   = 1u;
    PY32_TIM3->SR    = 0u;

    /* Start both PWM timers back-to-back for aligned stereo carriers. */
    PY32_TIM1->CNT = 0u;
    PY32_TIM3->CNT = 0u;
    PY32_TIM1->CR1 = (1u << 7) | 1u;
    PY32_TIM3->CR1 = (1u << 7) | 1u;

    /* EXTI starts ACK and TIM14 ends it. Neither handler may preempt the other. */
    PY32_NVIC_IPR(1) = (PY32_NVIC_IPR(1) & 0x00FF00FFu);           /* IRQ 5, 7 = prio 0 */
    PY32_NVIC_IPR(3) = (PY32_NVIC_IPR(3) & ~0x0000FF00u) | (0x40u << 8); /* IRQ 13 = prio 1 */
    PY32_NVIC_IPR(4) &= 0x00FFFFFFu;                             /* IRQ 19 = prio 0 */

    vox_exti_disable_all();
    PY32_NVIC_ISER = (1u << PY32_IRQ_EXTI0_1) | (1u << PY32_IRQ_EXTI4_15) | (1u << PY32_IRQ_TIM1_UP) | (1u << PY32_IRQ_TIM14);
    PY32_TIM1->DIER = 1u;
}

#if SND2LPT_BENCH
void vox_reboot_to_boot(void) {
    PY32_SCB_AIRCR = 0x05FA0004u;
    for (;;) {
    }
}

void uart_init(void) {
    PY32_RCC->APBENR2 |= PY32_RCC_USART1EN;
    /* PA2 = USART1_TX (AF1), PA3 = USART1_RX (AF1, pull-up). */
    gpio_set_af_low(PY32_GPIOA, 2u, 1u);
    gpio_set_af_low(PY32_GPIOA, 3u, 1u);
    PY32_GPIOA->PUPDR = (PY32_GPIOA->PUPDR & ~(3u << 6)) | (1u << 6);

    PY32_USART1->CR1 = 0u;
    PY32_USART1->BRR = (vox_sysclk_hz() + 57600u) / 115200u;
    PY32_USART1->CR1 = PY32_USART_CR1_UE | PY32_USART_CR1_TE | PY32_USART_CR1_RE;
}

void uart_putc(uint8_t ch) {
    while ((PY32_USART1->SR & PY32_USART_SR_TXE) == 0u) {
    }
    PY32_USART1->DR = ch;
}

void uart_puts(const char *s) {
    while (*s != '\0') {
        uart_putc((uint8_t)*s++);
    }
}

void uart_put_u32(uint32_t v) {
    char buf[12];
    uint32_t n = 0u;
    if (v == 0u) {
        uart_putc('0');
        return;
    }
    while (v > 0u) {
        buf[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u) {
        uart_putc((uint8_t)buf[--n]);
    }
}

int32_t uart_getc_nonblock(void) {
    uint32_t sr = PY32_USART1->SR;
    if (sr & (PY32_USART_SR_RXNE | PY32_USART_SR_ORE)) {
        uint8_t ch = (uint8_t)(PY32_USART1->DR & 0xFFu);
        if (sr & PY32_USART_SR_RXNE) {
            return (int32_t)ch;
        }
    }
    return -1;
}

void uart_flush_tx(void) {
    for (uint32_t t = 0u; t < 200000u && (PY32_USART1->SR & PY32_USART_SR_TC) == 0u; ++t) {
    }
}
#endif

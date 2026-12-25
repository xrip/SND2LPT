/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32F003_REGS_H
#define PY32F003_REGS_H

#include <stdint.h>

/* Direct-register definitions for PY32F003F18P6TU (verified against py32f003x8.h). */

typedef struct {
    volatile uint32_t CR;
    volatile uint32_t ICSCR;
    volatile uint32_t CFGR;
    volatile uint32_t PLLCFGR;
    volatile uint32_t RES0[2];
    volatile uint32_t CIER;
    volatile uint32_t CIFR;
    volatile uint32_t CICR;
    volatile uint32_t IOPRSTR;
    volatile uint32_t AHBRSTR;
    volatile uint32_t APBRSTR1;
    volatile uint32_t APBRSTR2;
    volatile uint32_t IOPENR;
    volatile uint32_t AHBENR;
    volatile uint32_t APBENR1;
    volatile uint32_t APBENR2;
} py32_rcc_t;

typedef struct {
    volatile uint32_t ACR;
    uint32_t          RES0;
    volatile uint32_t KEYR;
    uint32_t          RES1;
    volatile uint32_t SR;
    volatile uint32_t CR;
    uint32_t          RES2[58];
    volatile uint32_t TS0;
    volatile uint32_t TS1;
    volatile uint32_t TS2P;
    volatile uint32_t TPS3;
    volatile uint32_t TS3;
    volatile uint32_t PERTPE;
    volatile uint32_t SMERTPE;
    volatile uint32_t PRGTPE;
    volatile uint32_t PRETPE;
} py32_flash_t;

typedef struct {
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t OSPEEDR;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t LCKR;
    volatile uint32_t AFRL;
    volatile uint32_t AFRH;
    volatile uint32_t BRR;
} py32_gpio_t;

typedef struct {
    volatile uint32_t RTSR;      /* 0x00 */
    volatile uint32_t FTSR;      /* 0x04 */
    volatile uint32_t SWIER;     /* 0x08 */
    volatile uint32_t PR;        /* 0x0C */
    volatile uint32_t RES0[20];  /* 0x10..0x5C */
    volatile uint32_t EXTICR[3]; /* 0x60..0x68 */
    volatile uint32_t RES1[5];   /* 0x6C..0x7C */
    volatile uint32_t IMR;       /* 0x80 */
    volatile uint32_t EMR;       /* 0x84 */
} py32_exti_t;

typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t SMCR;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CCMR1;
    volatile uint32_t CCMR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint32_t RCR;
    volatile uint32_t CCR1;
    volatile uint32_t CCR2;
    volatile uint32_t CCR3;
    volatile uint32_t CCR4;
    volatile uint32_t BDTR;
} py32_tim_t;

typedef struct {
    volatile uint32_t SR;
    volatile uint32_t DR;
    volatile uint32_t BRR;
    volatile uint32_t CR1;
} py32_usart_t;

#define PY32_TIM3           ((py32_tim_t *)0x40000400u)
#define PY32_TIM14          ((py32_tim_t *)0x40002000u)
#define PY32_TIM1           ((py32_tim_t *)0x40012C00u)
#define PY32_USART1         ((py32_usart_t *)0x40013800u)
#define PY32_RCC            ((py32_rcc_t *)0x40021000u)
#define PY32_EXTI           ((py32_exti_t *)0x40021800u)
#define PY32_FLASH          ((py32_flash_t *)0x40022000u)
#define PY32_GPIOA          ((py32_gpio_t *)0x50000000u)
#define PY32_GPIOB          ((py32_gpio_t *)0x50000400u)
#define PY32_GPIOF          ((py32_gpio_t *)0x50001400u)

#define PY32_SYST_CSR       (*(volatile uint32_t *)0xE000E010u)
#define PY32_SYST_RVR       (*(volatile uint32_t *)0xE000E014u)
#define PY32_SYST_CVR       (*(volatile uint32_t *)0xE000E018u)
#define PY32_NVIC_ISER      (*(volatile uint32_t *)0xE000E100u)
#define PY32_NVIC_ICPR      (*(volatile uint32_t *)0xE000E280u)
#define PY32_NVIC_IPR(n)    (*(volatile uint32_t *)(0xE000E400u + ((uint32_t)(n) * 4u)))
#define PY32_SCB_VTOR       (*(volatile uint32_t *)0xE000ED08u)
#define PY32_SCB_AIRCR      (*(volatile uint32_t *)0xE000ED0Cu)

/* PY32F003 FLASH keys and control/status bits (from py32f003x8.h). */
#define PY32_FLASH_KEY1         0x45670123u
#define PY32_FLASH_KEY2         0xCDEF89ABu
#define PY32_FLASH_SR_EOP       (1u << 0)
#define PY32_FLASH_SR_WRPERR    (1u << 4)
#define PY32_FLASH_SR_BSY       (1u << 16)
#define PY32_FLASH_CR_PG        (1u << 0)
#define PY32_FLASH_CR_PER       (1u << 1)
#define PY32_FLASH_CR_PGSTRT    (1u << 19)
#define PY32_FLASH_CR_LOCK      (1u << 31)

/* NVIC IRQ numbers used on PY32F003x8. */
#define PY32_IRQ_EXTI0_1    5u
#define PY32_IRQ_EXTI4_15   7u
#define PY32_IRQ_TIM1_UP    13u
#define PY32_IRQ_TIM14      19u

/* RCC peripheral clock enable bits. */
#define PY32_RCC_GPIOAEN    (1u << 0)
#define PY32_RCC_GPIOBEN    (1u << 1)
#define PY32_RCC_GPIOFEN    (1u << 5)
#define PY32_RCC_TIM3EN     (1u << 1)
#define PY32_RCC_TIM14EN    (1u << 15)
#define PY32_RCC_TIM1EN     (1u << 11)
#define PY32_RCC_USART1EN   (1u << 14)

/* USART1 flags and control bits. */
#define PY32_USART_SR_ORE   (1u << 3)
#define PY32_USART_SR_RXNE  (1u << 5)
#define PY32_USART_SR_TC    (1u << 6)
#define PY32_USART_SR_TXE   (1u << 7)
#define PY32_USART_CR1_RE   (1u << 2)
#define PY32_USART_CR1_TE   (1u << 3)
#define PY32_USART_CR1_UE   (1u << 13)

#endif /* PY32F003_REGS_H */

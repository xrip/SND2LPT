/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef CH32V003_REGS_H
#define CH32V003_REGS_H

#include <stdint.h>

/* Minimal bare-metal register definitions for WCH CH32V003F4P6 (QingKe V2A RV32EC). */

typedef struct {
    volatile uint32_t CTLR;
    volatile uint32_t CFGR0;
    volatile uint32_t INTR;
    volatile uint32_t APB2PRSTR;
    volatile uint32_t APB1PRSTR;
    volatile uint32_t AHBPCENR;
    volatile uint32_t APB2PCENR;
    volatile uint32_t APB1PCENR;
    volatile uint32_t RESERVED0;
    volatile uint32_t RSTSCKR;
} ch32_rcc_t;

typedef struct {
    volatile uint32_t ACTLR;
    volatile uint32_t KEYR;
    volatile uint32_t OBKEYR;
    volatile uint32_t STATR;
    volatile uint32_t CTLR;
    volatile uint32_t ADDR;
    volatile uint32_t RESERVED;
    volatile uint32_t OBR;
    volatile uint32_t WPR;
    volatile uint32_t MODEKEYR;
    volatile uint32_t BOOT_MODEKEYR;
} ch32_flash_t;

typedef struct {
    volatile uint32_t RESERVED0;
    volatile uint32_t PCFR1;
    volatile uint32_t EXTICR;
} ch32_afio_t;

typedef struct {
    volatile uint32_t CFGLR;
    volatile uint32_t CFGHR;
    volatile uint32_t INDR;
    volatile uint32_t OUTDR;
    volatile uint32_t BSHR;
    volatile uint32_t BCR;
    volatile uint32_t LCKR;
} ch32_gpio_t;

typedef struct {
    volatile uint32_t INTENR;
    volatile uint32_t EVENR;
    volatile uint32_t RTENR;
    volatile uint32_t FTENR;
    volatile uint32_t SWIEVR;
    volatile uint32_t INTFR;
} ch32_exti_t;

typedef struct {
    volatile uint32_t CTLR1;
    volatile uint32_t CTLR2;
    volatile uint32_t SMCFGR;
    volatile uint32_t DMAINTENR;
    volatile uint32_t INTFR;
    volatile uint32_t SWEVGR;
    volatile uint32_t CHCTLR1;
    volatile uint32_t CHCTLR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ATRLR;
    volatile uint32_t RPTCR;
    volatile uint32_t CH1CVR;
    volatile uint32_t CH2CVR;
    volatile uint32_t CH3CVR;
    volatile uint32_t CH4CVR;
    volatile uint32_t BDTR;
} ch32_tim_t;

typedef struct {
    volatile uint32_t ISR[8];
    volatile uint32_t IPR[8];
    volatile uint32_t ITHRESDR;
    volatile uint32_t RESERVED0;
    volatile uint32_t CFGR;
    volatile uint32_t GISR;
    volatile uint8_t  VTFIDR[4];
    uint8_t           RESERVED1[12];
    volatile uint32_t VTFADDR[4];
    uint8_t           RESERVED2[0x90];
    volatile uint32_t IENR[8];
    uint8_t           RESERVED3[0x60];
    volatile uint32_t IRER[8];
    uint8_t           RESERVED4[0x60];
    volatile uint32_t IPSR[8];
    uint8_t           RESERVED5[0x60];
    volatile uint32_t IPRR[8];
    uint8_t           RESERVED6[0x60];
    volatile uint32_t IACTR[8];
    uint8_t           RESERVED7[0xE0];
    volatile uint8_t  IPRIOR[256];
    uint8_t           RESERVED8[0x810];
    volatile uint32_t SCTLR;
} ch32_pfic_t;

typedef struct {
    volatile uint32_t CTLR;
    volatile uint32_t SR;
    volatile uint32_t CNT;
    volatile uint32_t RESERVED0;
    volatile uint32_t CMP;
    volatile uint32_t RESERVED1;
} ch32_stk_t;

#define CH32_TIM2   ((ch32_tim_t   *)0x40000000u)
#define CH32_AFIO   ((ch32_afio_t  *)0x40010000u)
#define CH32_EXTI   ((ch32_exti_t  *)0x40010400u)
#define CH32_GPIOA  ((ch32_gpio_t  *)0x40010800u)
#define CH32_GPIOC  ((ch32_gpio_t  *)0x40011000u)
#define CH32_GPIOD  ((ch32_gpio_t  *)0x40011400u)
#define CH32_TIM1   ((ch32_tim_t   *)0x40012C00u)
#define CH32_RCC    ((ch32_rcc_t   *)0x40021000u)
#define CH32_FLASH  ((ch32_flash_t *)0x40022000u)
#define CH32_PFIC   ((ch32_pfic_t  *)0xE000E000u)
#define CH32_STK    ((ch32_stk_t   *)0xE000F000u)

/* RCC APB2PCENR bits */
#define CH32_RCC_AFIOEN  (1u << 0)
#define CH32_RCC_IOPAEN  (1u << 2)
#define CH32_RCC_IOPCEN  (1u << 4)
#define CH32_RCC_IOPDEN  (1u << 5)
#define CH32_RCC_TIM1EN  (1u << 11)

/* RCC APB1PCENR bits */
#define CH32_RCC_TIM2EN  (1u << 0)

/* PFIC IRQ numbers */
#define CH32_IRQ_EXTI7_0 20u
#define CH32_IRQ_TIM1_UP 35u
#define CH32_IRQ_TIM2    38u

/* FLASH keys and control bits */
#define CH32_FLASH_KEY1         0x45670123u
#define CH32_FLASH_KEY2         0xCDEF89ABu
#define CH32_FLASH_STATR_BSY    (1u << 0)
#define CH32_FLASH_STATR_BOOT   (1u << 14)
#define CH32_FLASH_CTLR_STRT    (1u << 6)
#define CH32_FLASH_CTLR_LOCK    (1u << 7)
#define CH32_FLASH_CTLR_PAGE_PG (1u << 16)
#define CH32_FLASH_CTLR_PAGE_ER (1u << 17)
#define CH32_FLASH_CTLR_BUFLOAD (1u << 18)
#define CH32_FLASH_CTLR_BUFRST  (1u << 19)

/* SRAM magic cookie shared between user firmware and 0x1FFFF000 LPT bootloader. */
#define CH32_BOOT_MAGIC_ADDR    0x200007F0u
#define CH32_BOOT_MAGIC_VAL     0x564F5846u

/* AFIO EXTICR port code */
#define CH32_PORT_D      3u

static inline void pfic_enable_irq(uint32_t irq) {
    CH32_PFIC->IENR[irq >> 5] = 1u << (irq & 31u);
}

static inline void pfic_clear_pending(uint32_t irq) {
    CH32_PFIC->IPRR[irq >> 5] = 1u << (irq & 31u);
}

static inline void pfic_set_priority(uint32_t irq, uint8_t prio) {
    CH32_PFIC->IPRIOR[irq] = prio;
}

static inline void ch32_reboot_to(uint32_t boot_mode) {
    CH32_FLASH->KEYR = CH32_FLASH_KEY1;
    CH32_FLASH->KEYR = CH32_FLASH_KEY2;
    CH32_FLASH->BOOT_MODEKEYR = CH32_FLASH_KEY1;
    CH32_FLASH->BOOT_MODEKEYR = CH32_FLASH_KEY2;
    CH32_FLASH->STATR = boot_mode;
    CH32_FLASH->CTLR = CH32_FLASH_CTLR_LOCK;
    CH32_PFIC->SCTLR = 1u << 31;
    for (;;) {
    }
}

#endif /* CH32V003_REGS_H */

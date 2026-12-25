/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * PY32F003F18P6TU RAM-resident LPT Flasher (VOXF v1 protocol).
 * Copied to SRAM 0x20000000 on demand (0 B runtime SRAM overhead).
 * Self-contained Thumb-1 code: no static arrays or external calls, so all
 * branches and literal pools stay PC-relative after copying to SRAM.
 */

#include <stddef.h>
#include <stdint.h>
#include "py32f003_regs.h"

#define PY32_FLASH_BASE  0x08000000u
#define PY32_PAGE_SIZE   128u
#define PY32_MAX_PAGES   512u
#define PY32_RAM_BASE    0x20000000u
#define PY32_RAM_TOP     0x20002000u

#define CHIP_ID_PY32     0x32u
#define PAGE_SHIFT_PY32  7u
#define MAX_KB_PY32      64u

#define ST_OK            0x5Au
#define ST_BAD_CSUM      0xE1u
#define ST_BAD_VERIFY    0xE2u
#define ST_BAD_RANGE     0xE3u

_Static_assert(offsetof(py32_flash_t, KEYR)   == 0x08u &&
               offsetof(py32_flash_t, SR)     == 0x10u &&
               offsetof(py32_flash_t, CR)     == 0x14u &&
               offsetof(py32_flash_t, TS0)    == 0x100u &&
               offsetof(py32_flash_t, PRETPE) == 0x120u, "py32_flash_t layout");

static inline __attribute__((always_inline)) void py32_ack_set(uint32_t high) {
    PY32_GPIOA->BSRR = high ? (1u << 13) : (1u << (13u + 16u));
}

static inline __attribute__((always_inline)) uint32_t py32_clk_read(void) {
    return (PY32_GPIOA->IDR >> 12) & 1u;
}

static inline __attribute__((always_inline)) uint8_t py32_recv_byte(uint32_t *clk, uint32_t defer_ack) {
    uint32_t want = *clk ^ 1u;
    while (py32_clk_read() != want) {
    }
    *clk = want;
    uint8_t b = (uint8_t)(PY32_GPIOA->IDR & 0xFFu);
    if (!defer_ack) {
        py32_ack_set(want);
    }
    return b;
}

static inline __attribute__((always_inline)) void py32_send_byte(uint8_t val) {
    while (py32_clk_read() != 0u) {
    }
    for (uint32_t i = 0u; i < 8u; ++i) {
        while (py32_clk_read() == 0u) {
        }
        py32_ack_set((val >> i) & 1u);
        while (py32_clk_read() != 0u) {
        }
    }
    py32_ack_set(0u);
}

/* Position-independent RAM flasher copied to 0x20000000 before erasing Flash. */
__attribute__((noinline, section(".text.py32_lpt_flash_ram")))
static void py32_lpt_flash_ram(void) {
    /* Switch SYSCLK from 48 MHz PLL to HSI (24 MHz) and load factory Flash timings. */
    PY32_RCC->CFGR &= ~7u;
    while (((PY32_RCC->CFGR >> 3) & 7u) != 0u) {
    }
    PY32_RCC->CR &= ~(1u << 24);
    PY32_FLASH->ACR = 0u;

    /* Unlock Flash controller. */
    if ((PY32_FLASH->CR & PY32_FLASH_CR_LOCK) != 0u) {
        PY32_FLASH->KEYR = PY32_FLASH_KEY1;
        PY32_FLASH->KEYR = PY32_FLASH_KEY2;
    }

    /* Apply factory Flash timing parameters for current HSI_FS (0..4). */
    uint32_t hsi_fs = (PY32_RCC->ICSCR >> 13) & 7u;
    uint32_t tbase = 0x1FFF0F1Cu + ((hsi_fs < 5u) ? (hsi_fs * 20u) : 0u);
    volatile const uint32_t *tp = (volatile const uint32_t *)tbase;
    uint32_t p0 = tp[0], p1 = tp[1], p2 = tp[2], p3 = tp[3], p4 = tp[4];
    PY32_FLASH->TS0     = p0 & 0xFFu;
    PY32_FLASH->TS3     = (p0 >> 8) & 0xFFu;
    PY32_FLASH->TS1     = (p0 >> 16) & 0x1FFu;
    PY32_FLASH->TS2P    = p1 & 0xFFu;
    PY32_FLASH->TPS3    = (p1 >> 16) & 0x7FFu;
    PY32_FLASH->PERTPE  = p2 & 0x1FFFFu;
    PY32_FLASH->SMERTPE = p3 & 0x1FFFFu;
    PY32_FLASH->PRGTPE  = p4 & 0xFFFFu;
    PY32_FLASH->PRETPE  = (p4 >> 16) & 0x3FFFu;

    /* Sliding-window sync on "VOXF" with clk aligned to 0. */
    while (py32_clk_read() != 0u) {
    }
    uint32_t clk = 0u;
    py32_ack_set(0u);
    uint32_t win = 0u;
    while (win != 0x564F5846u || clk != 0u) {
        win = (win << 8) | (uint32_t)py32_recv_byte(&clk, 0u);
    }

    /* Send 4-byte device info so DOS autodetects PY32F003. */
    py32_send_byte(CHIP_ID_PY32);
    py32_send_byte(PAGE_SHIFT_PY32);
    py32_send_byte(MAX_KB_PY32);
    py32_send_byte((uint8_t)(CHIP_ID_PY32 ^ PAGE_SHIFT_PY32 ^ MAX_KB_PY32 ^ 0xA5u));

    uint32_t page_words[32];
    uint8_t *page_bytes = (uint8_t *)page_words;

    for (;;) {
        clk = 0u;
        uint8_t cmd = py32_recv_byte(&clk, 0u);
        uint8_t a1  = py32_recv_byte(&clk, 0u);

        if (cmd == 'G' && a1 == 'O') {
            py32_send_byte(ST_OK);
            for (volatile uint32_t d = 0u; d < 20000u; ++d) {
            }
            PY32_FLASH->CR |= PY32_FLASH_CR_LOCK;
            PY32_SCB_AIRCR = 0x05FA0004u;
            for (;;) {
            }
        }

        if (cmd == 'P') {
            uint8_t page_lo = a1;
            uint8_t page_hi = py32_recv_byte(&clk, 0u);
            (void)py32_recv_byte(&clk, 0u); /* reserved */

            uint8_t xsum = (uint8_t)(page_lo ^ page_hi);
            uint8_t asum = (uint8_t)(page_lo + page_hi);
            for (uint32_t i = 0u; i < PY32_PAGE_SIZE; ++i) {
                uint8_t b = py32_recv_byte(&clk, 0u);
                page_bytes[i] = b;
                xsum ^= b;
                asum = (uint8_t)(asum + b);
            }
            uint8_t rx_xor = py32_recv_byte(&clk, 0u);
            uint8_t rx_add = py32_recv_byte(&clk, 1u); /* Defer ACK until write finishes. */

            uint32_t page_idx = (uint32_t)page_lo | ((uint32_t)page_hi << 8);
            uint8_t st = ST_OK;
            if (xsum != rx_xor || asum != rx_add) {
                st = ST_BAD_CSUM;
            } else if (page_idx >= PY32_MAX_PAGES) {
                st = ST_BAD_RANGE;
            } else {
                uint32_t addr = PY32_FLASH_BASE + (page_idx << PAGE_SHIFT_PY32);
                volatile uint32_t *dst = (volatile uint32_t *)addr;

                /* 128-byte page erase. */
                while ((PY32_FLASH->SR & PY32_FLASH_SR_BSY) != 0u) {
                }
                PY32_FLASH->SR = PY32_FLASH_SR_EOP | PY32_FLASH_SR_WRPERR;
                PY32_FLASH->CR |= PY32_FLASH_CR_PER;
                dst[0] = 0xFFu;
                while ((PY32_FLASH->SR & PY32_FLASH_SR_BSY) != 0u) {
                }
                PY32_FLASH->CR &= ~PY32_FLASH_CR_PER;

                /* 128-byte page program (set PGSTRT right before writing word 31). */
                PY32_FLASH->CR |= PY32_FLASH_CR_PG;
                for (uint32_t i = 0u; i < 32u; ++i) {
                    if (i == 31u) {
                        PY32_FLASH->CR |= PY32_FLASH_CR_PGSTRT;
                    }
                    dst[i] = page_words[i];
                }
                while ((PY32_FLASH->SR & PY32_FLASH_SR_BSY) != 0u) {
                }
                PY32_FLASH->CR &= ~(PY32_FLASH_CR_PG | PY32_FLASH_CR_PGSTRT);

                for (uint32_t i = 0u; i < 32u; ++i) {
                    if (dst[i] != page_words[i]) {
                        st = ST_BAD_VERIFY;
                        break;
                    }
                }
            }

            py32_ack_set(clk);
            py32_send_byte(st);
        }
    }
}

void py32_enter_lpt_flash(void) {
    __asm__ volatile ("cpsid i" ::: "memory");
    PY32_TIM1->DIER = 0u;
    PY32_TIM14->DIER = 0u;
    PY32_EXTI->IMR = 0u;
    PY32_TIM1->CR1 = 0u;
    PY32_TIM3->CR1 = 0u;

    /* Copy the position-independent flasher (<= 1,536 B) into SRAM 0x20000000. */
    const uint32_t *src = (const uint32_t *)((uintptr_t)py32_lpt_flash_ram & ~1u);
    volatile uint32_t *dst = (volatile uint32_t *)PY32_RAM_BASE;
    for (uint32_t i = 0u; i < 384u; ++i) {
        dst[i] = src[i];
    }

    __asm__ volatile (
        "dsb\n"
        "isb\n"
        "mov sp, %0\n"
        "bx  %1\n"
        :
        : "r" (PY32_RAM_TOP), "r" (PY32_RAM_BASE | 1u)
        : "memory"
    );
    for (;;) {
    }
}

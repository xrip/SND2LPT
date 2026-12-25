/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * CH32V003F4P6 LPT Bootloader (lives in 1,920 B System Boot Flash at 0x1FFFF000).
 * Implements the shared VOXF v1 LPT parallel flash protocol:
 *   PC0..PC7 = D0..D7, PD3 = INIT (clock), PA1 = ACK (return), PA2 = MODE button.
 */

#include <stdint.h>
#include "ch32v003_regs.h"

#define USER_FLASH_BASE 0x08000000u
#define PAGE_SIZE       64u
#define MAX_PAGES       256u

#define CHIP_ID_CH32    0x33u
#define PAGE_SHIFT_CH32 6u
#define MAX_KB_CH32     16u

#define ST_OK           0x5Au
#define ST_BAD_CSUM     0xE1u
#define ST_BAD_VERIFY   0xE2u
#define ST_BAD_RANGE    0xE3u

static inline void ack_set(uint32_t high) {
    CH32_GPIOA->BSHR = high ? (1u << 1) : (1u << (1u + 16u));
}

static inline uint32_t clk_read(void) {
    return (CH32_GPIOD->INDR >> 3) & 1u;
}

static uint8_t lpt_recv_byte(uint32_t *clk_phase, uint32_t defer_ack) {
    uint32_t want = *clk_phase ^ 1u;
    while (clk_read() != want) {
    }
    *clk_phase = want;
    uint8_t b = (uint8_t)(CH32_GPIOC->INDR & 0xFFu);
    if (!defer_ack) {
        ack_set(want);
    }
    return b;
}

static void lpt_send_byte(uint8_t val) {
    while (clk_read() != 0u) {
    }
    for (uint32_t i = 0u; i < 8u; ++i) {
        while (clk_read() == 0u) {
        }
        ack_set((val >> i) & 1u);
        while (clk_read() != 0u) {
        }
    }
    ack_set(0u);
}

static uint8_t flash_write_page(uint32_t page_idx, const uint32_t words[16]) {
    uint32_t addr = USER_FLASH_BASE + (page_idx << PAGE_SHIFT_CH32);
    volatile uint32_t *dst = (volatile uint32_t *)addr;

    /* Fast 64-byte page erase. */
    CH32_FLASH->CTLR = CH32_FLASH_CTLR_PAGE_ER;
    CH32_FLASH->ADDR = addr;
    CH32_FLASH->CTLR = CH32_FLASH_CTLR_PAGE_ER | CH32_FLASH_CTLR_STRT;
    while ((CH32_FLASH->STATR & CH32_FLASH_STATR_BSY) != 0u) {
    }

    /* Fast 64-byte page program. */
    CH32_FLASH->CTLR = CH32_FLASH_CTLR_PAGE_PG;
    CH32_FLASH->CTLR = CH32_FLASH_CTLR_PAGE_PG | CH32_FLASH_CTLR_BUFRST;
    while ((CH32_FLASH->STATR & CH32_FLASH_STATR_BSY) != 0u) {
    }
    CH32_FLASH->ADDR = addr;
    for (uint32_t i = 0u; i < 16u; ++i) {
        dst[i] = words[i];
        CH32_FLASH->CTLR = CH32_FLASH_CTLR_PAGE_PG | CH32_FLASH_CTLR_BUFLOAD;
        while ((CH32_FLASH->STATR & CH32_FLASH_STATR_BSY) != 0u) {
        }
    }
    CH32_FLASH->CTLR = CH32_FLASH_CTLR_PAGE_PG | CH32_FLASH_CTLR_STRT;
    while ((CH32_FLASH->STATR & CH32_FLASH_STATR_BSY) != 0u) {
    }
    CH32_FLASH->CTLR = 0u;

    for (uint32_t i = 0u; i < 16u; ++i) {
        if (dst[i] != words[i]) {
            return ST_BAD_VERIFY;
        }
    }
    return ST_OK;
}

void boot_main(void) {
    CH32_RCC->APB2PCENR |= CH32_RCC_IOPAEN | CH32_RCC_IOPCEN | CH32_RCC_IOPDEN;

    /* PA2 = MODE button (pull-up), PA1 = ACK output (LOW). */
    CH32_GPIOA->CFGLR = (CH32_GPIOA->CFGLR & ~0x00000FF0u) | 0x00000830u;
    CH32_GPIOA->BSHR = (1u << 2) | (1u << (1u + 16u));

    /* Short settle delay for PA2 pull-up before sampling. */
    for (volatile uint32_t d = 0u; d < 2000u; ++d) {
    }

    volatile uint32_t *magic_ptr = (volatile uint32_t *)CH32_BOOT_MAGIC_ADDR;
    uint32_t want_boot = (*magic_ptr == CH32_BOOT_MAGIC_VAL) ||
                         ((CH32_GPIOA->INDR & (1u << 2)) == 0u) ||
                         (*(volatile const uint32_t *)USER_FLASH_BASE == 0xFFFFFFFFu);
    *magic_ptr = 0u;

    if (!want_boot) {
        ch32_reboot_to(0u);
    }

    /* PC0..PC7 = LPT D0..D7 floating input, PD3 = LPT INIT pull-up input. */
    CH32_GPIOC->CFGLR = 0x44444444u;
    CH32_GPIOD->CFGLR = (CH32_GPIOD->CFGLR & ~(0xFu << 12)) | (0x8u << 12);
    CH32_GPIOD->BSHR = 1u << 3;

    /* Unlock CH32V003 standard and fast page programming. */
    CH32_FLASH->KEYR = CH32_FLASH_KEY1;
    CH32_FLASH->KEYR = CH32_FLASH_KEY2;
    CH32_FLASH->MODEKEYR = CH32_FLASH_KEY1;
    CH32_FLASH->MODEKEYR = CH32_FLASH_KEY2;

    /* Sliding-window sync on "VOXF" tolerates an extra 0xED trigger if already in bootloader. */
    while (clk_read() != 0u) {
    }
    uint32_t clk = 0u;
    ack_set(0u);
    uint32_t win = 0u;
    while (win != CH32_BOOT_MAGIC_VAL || clk != 0u) {
        win = (win << 8) | (uint32_t)lpt_recv_byte(&clk, 0u);
    }

    /* Send 4-byte device info so DOS autodetects CH32V003. */
    lpt_send_byte(CHIP_ID_CH32);
    lpt_send_byte(PAGE_SHIFT_CH32);
    lpt_send_byte(MAX_KB_CH32);
    lpt_send_byte((uint8_t)(CHIP_ID_CH32 ^ PAGE_SHIFT_CH32 ^ MAX_KB_CH32 ^ 0xA5u));

    uint32_t page_words[16];
    uint8_t *page_bytes = (uint8_t *)page_words;

    for (;;) {
        clk = 0u;
        uint8_t cmd = lpt_recv_byte(&clk, 0u);
        uint8_t a1  = lpt_recv_byte(&clk, 0u);

        if (cmd == 'G' && a1 == 'O') {
            lpt_send_byte(ST_OK);
            for (volatile uint32_t d = 0u; d < 20000u; ++d) {
            }
            ch32_reboot_to(0u);
        }

        if (cmd == 'P') {
            uint8_t page_lo = a1;
            uint8_t page_hi = lpt_recv_byte(&clk, 0u);
            (void)lpt_recv_byte(&clk, 0u); /* reserved */

            uint8_t xsum = (uint8_t)(page_lo ^ page_hi);
            uint8_t asum = (uint8_t)(page_lo + page_hi);
            for (uint32_t i = 0u; i < PAGE_SIZE; ++i) {
                uint8_t b = lpt_recv_byte(&clk, 0u);
                page_bytes[i] = b;
                xsum ^= b;
                asum = (uint8_t)(asum + b);
            }
            uint8_t rx_xor = lpt_recv_byte(&clk, 0u);
            uint8_t rx_add = lpt_recv_byte(&clk, 1u); /* Defer ACK until write finishes. */

            uint32_t page_idx = (uint32_t)page_lo | ((uint32_t)page_hi << 8);
            uint8_t st;
            if (xsum != rx_xor || asum != rx_add) {
                st = ST_BAD_CSUM;
            } else if (page_idx >= MAX_PAGES) {
                st = ST_BAD_RANGE;
            } else {
                st = flash_write_page(page_idx, page_words);
            }

            ack_set(clk); /* Release final byte handshake. */
            lpt_send_byte(st);
        }
    }
}

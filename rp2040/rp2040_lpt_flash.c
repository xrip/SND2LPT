/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* VOXF uses INIT as the clock. Keep the application in RAM until GO. */
#include <stdbool.h>
#include <string.h>
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "hardware/watchdog.h"
#include "rp2040_hal.h"
#include "rp2040_lpt_flash.h"
#include "roland/bank.h"
#include "../common/voxf.h"

#define PAGE_SHIFT    7u
#define PAGE_SIZE     (1u << PAGE_SHIFT)
#define BANK_BASE     (LPT_IMAGE_KB * 1024u)
#define LA_TAG_OFFSET (BANK_BASE + sizeof la_pcm + sizeof la_banks)
#define HOST_LIMIT_US 5000000u /* A floppy drive can delay the next page for some seconds. */

lpt_input_t lpt_input;
static bool g_clock, g_host_lost;
static uint32_t image_size, bank_next, bank_end;
static uint8_t sector[FLASH_SECTOR_SIZE], gm_header[FLASH_PAGE_SIZE];
static bool bank_dirty, gm_pending;

static uint32_t wait_clock(bool high) {
    uint32_t start = time_us_32();
    while (!g_host_lost) {
        if (((lpt_levels() & LPT_INIT) != 0u) == high) {
            busy_wait_us_32(1u); /* Ignore ringing on the clock edge. */
            uint32_t levels = lpt_levels();
            if (((levels & LPT_INIT) != 0u) == high) { return levels; }
        }
        g_host_lost = time_us_32() - start >= HOST_LIMIT_US;
    }
    return 0u;
}

static uint8_t receive_without_ack(void) {
    g_clock = !g_clock;
    return (uint8_t)wait_clock(g_clock);
}

static void acknowledge(void) {
    gpio_put(PIN_LPT_ACK, g_clock);
}

static uint8_t receive_byte(void) {
    uint8_t value = receive_without_ack();
    acknowledge();
    return value;
}

static void send_byte(uint8_t value) {
    for (uint32_t bit = 0u; bit < 8u; ++bit) {
        wait_clock(true);
        gpio_put(PIN_LPT_ACK, (value >> bit) & 1u);
        wait_clock(false);
    }
    gpio_put(PIN_LPT_ACK, false);
}

static uint32_t round_up(uint32_t value, uint32_t unit) {
    return (value + unit - 1u) & ~(unit - 1u);
}

static uint8_t begin_bank(uint8_t lo, uint8_t status) {
    uint8_t hi = receive_byte();
    uint8_t check = receive_without_ack();
    if (g_host_lost || check != (uint8_t)(lo ^ hi ^ 0xA5u)) return VOXF_CHECKSUM;
    uint32_t size = (lo | (uint32_t)hi << 8) << PAGE_SHIFT;
    if (status != VOXF_OK || !image_size || bank_end || size < FLASH_SECTOR_SIZE || size % FLASH_PAGE_SIZE)
        return VOXF_RANGE;

    /* The same executable runs on boards with different flash chips. */
    uint8_t tx[4] = { 0x9F, 0, 0, 0 }, id[4];
    uint32_t irq = save_and_disable_interrupts();
    flash_do_cmd(tx, id, sizeof tx);
    restore_interrupts(irq);
    if (!id[1] || id[1] == 0xFFu || id[3] < 20 || id[3] > 31 || BANK_BASE + size > (1u << id[3]) ||
        BANK_BASE + size > PICO_FLASH_SIZE_BYTES) return VOXF_CAPACITY;
    bank_next = BANK_BASE;
    bank_end = BANK_BASE + size;
    return VOXF_OK;
}

/* The cores and the active DMA channels use SRAM while XIP is offline. */
static uint8_t write_flash(uint32_t offset, const uint8_t *data, uint32_t size, bool erase) {
    const void *flash = (const void *)(XIP_BASE + offset);
    if (!memcmp(flash, data, size)) return VOXF_OK;
    uint32_t irq = save_and_disable_interrupts();
    if (erase) flash_range_erase(offset, round_up(size, FLASH_SECTOR_SIZE));
    flash_range_program(offset, data, size);
    restore_interrupts(irq);
    return memcmp(flash, data, size) == 0 ? VOXF_OK : VOXF_VERIFY;
}

static uint8_t write_sector(void) {
    uint32_t offset = (bank_next - 1u) & ~(FLASH_SECTOR_SIZE - 1u);
    if (offset == BANK_BASE) {
        bank_dirty = true;
        /* Invalidate the old Roland tag before replacing any of its samples.
         * The new tag is in the last sector. GM has its magic in the first page. */
        if (*(const uint32_t *)(XIP_BASE + LA_TAG_OFFSET) == LA_BANK_TAG) {
            uint32_t irq = save_and_disable_interrupts();
            flash_range_erase(LA_TAG_OFFSET & ~(FLASH_SECTOR_SIZE - 1u), FLASH_SECTOR_SIZE);
            restore_interrupts(irq);
            if (*(const volatile uint32_t *)(XIP_BASE + LA_TAG_OFFSET) == LA_BANK_TAG)
                return VOXF_VERIFY;
        }
        if (!memcmp(sector, "GMWB", 4)) {
            memcpy(gm_header, sector, sizeof gm_header);
            memset(sector, 0xFF, sizeof gm_header);
            gm_pending = true;
        }
    }
    return write_flash(offset, sector, bank_next - offset, true);
}

static uint8_t receive_page(uint8_t lo) {
    uint8_t data[PAGE_SIZE];
    uint8_t hi = receive_byte();
    (void)receive_byte(); /* Reserved. */
    uint8_t xor_sum = lo ^ hi;
    uint8_t add_sum = lo + hi;
    for (uint32_t i = 0u; i < PAGE_SIZE; ++i) {
        data[i] = receive_byte();
        xor_sum ^= data[i];
        add_sum += data[i];
    }
    uint8_t x = receive_byte();
    uint8_t sum = receive_without_ack();
    if (g_host_lost || x != xor_sum || sum != add_sum) return VOXF_CHECKSUM;

    uint32_t offset = (lo | (uint32_t)hi << 8) << PAGE_SHIFT;
    if (!bank_end) {
        if (offset != image_size || offset >= sizeof lpt_input.image) return VOXF_RANGE;
        memcpy(lpt_input.image + offset, data, PAGE_SIZE);
        image_size += PAGE_SIZE;
    } else {
        if (offset != bank_next || offset >= bank_end) return VOXF_RANGE;
        memcpy(sector + offset % FLASH_SECTOR_SIZE, data, PAGE_SIZE);
        bank_next += PAGE_SIZE;
        /* Hold the last sector until GO confirms the complete transfer. */
        if (bank_next != bank_end && bank_next % FLASH_SECTOR_SIZE == 0u) return write_sector();
    }
    return VOXF_OK;
}

static uint8_t finish(void) {
    if (!image_size || bank_next != bank_end) return VOXF_RANGE;
    if (bank_end) {
        if (write_sector() != VOXF_OK) return VOXF_VERIFY;
        if (gm_pending && write_flash(BANK_BASE, gm_header, sizeof gm_header, false) != VOXF_OK)
            return VOXF_VERIFY;
    }
    uint32_t size = round_up(image_size, FLASH_PAGE_SIZE);
    memset(lpt_input.image + image_size, 0xFF, size - image_size);
    return write_flash(0u, lpt_input.image, size, true);
}

void lpt_flash(void) {
    g_clock = g_host_lost = bank_dirty = gm_pending = false;
    image_size = bank_next = bank_end = 0;
    wait_clock(false);
    acknowledge();

    uint32_t window = 0u;
    while (window != 0x564F5846u || g_clock) { /* "VOXF" */
        window = (window << 8) | receive_byte();
        if (g_host_lost) return;
    }
    send_byte(VOXF_RP2040);
    send_byte(PAGE_SHIFT);
    send_byte(LPT_IMAGE_KB | VOXF_BANKS); /* Bit 7 enables the bank command. */
    send_byte(VOXF_RP2040 ^ PAGE_SHIFT ^ LPT_IMAGE_KB ^ VOXF_BANKS ^ 0xA5u);

    uint8_t status = VOXF_RANGE;
    while (!g_host_lost) {
        uint8_t command = receive_byte();
        uint8_t argument = receive_without_ack();
        if (g_host_lost) break;
        if (command == 'G' && argument == 'O') {
            if (status == VOXF_OK) status = finish();
            acknowledge();
            send_byte(status);
            if (status == VOXF_OK || bank_dirty) watchdog_reboot(0u, 0u, 0u);
            return;
        }
        acknowledge();
        if (command == 'P') status = receive_page(argument);
        else if (command == 'B') status = begin_bank(argument, status);
        else { status = VOXF_RANGE; continue; }
        /* The PC waits for the final ACK while a flash sector is busy. */
        acknowledge();
        send_byte(status);
        if (status == VOXF_VERIFY) break;
    }
    /* Discard cached pointers into a partially replaced bank. */
    if (bank_dirty) watchdog_reboot(0u, 0u, 0u);
}

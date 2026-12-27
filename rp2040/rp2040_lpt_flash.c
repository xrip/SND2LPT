/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * LPT firmware update with the VOXF v1 protocol of SND2LPT.COM. INIT is the clock.
 * The complete image goes to RAM first, so a broken transfer keeps the installed firmware.
 */
#include <stdbool.h>
#include <string.h>
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "hardware/watchdog.h"
#include "rp2040_hal.h"
#include "rp2040_lpt_flash.h"

#define CHIP_ID       0x40u
#define PAGE_SHIFT    7u
#define PAGE_SIZE     (1u << PAGE_SHIFT)
#define HOST_LIMIT_US 5000000u /* A floppy drive can delay the next page for some seconds. */

#define ST_OK         0x5Au
#define ST_BAD_CSUM   0xE1u
#define ST_BAD_VERIFY 0xE2u
#define ST_BAD_RANGE  0xE3u

lpt_input_t lpt_input;
static bool    g_clock;
static bool    g_host_lost; /* After a timeout, all waits end at once. */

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

static uint8_t receive_page(uint32_t page, uint32_t *image_size) {
    uint8_t data[PAGE_SIZE];
    uint8_t page_high = receive_byte();
    (void)receive_byte(); /* Reserved. */
    uint8_t xor_sum = (uint8_t)page ^ page_high;
    uint8_t add_sum = (uint8_t)page + page_high;
    for (uint32_t i = 0u; i < PAGE_SIZE; ++i) {
        data[i] = receive_byte();
        xor_sum ^= data[i];
        add_sum += data[i];
    }
    bool xor_ok = receive_byte() == xor_sum;
    bool add_ok = receive_byte() == add_sum;
    if (!xor_ok || !add_ok) { return ST_BAD_CSUM; }

    uint32_t offset = (page | (uint32_t)page_high << 8) << PAGE_SHIFT;
    if (offset != *image_size || offset >= sizeof lpt_input.image) { return ST_BAD_RANGE; }
    memcpy(&lpt_input.image[offset], data, PAGE_SIZE);
    *image_size += PAGE_SIZE;
    return ST_OK;
}

static uint32_t round_up(uint32_t value, uint32_t unit) {
    return (value + unit - 1u) / unit * unit;
}

/* All firmware code and data are in RAM, so the flash can be offline here. */
static uint8_t write_image(uint32_t image_size) {
    uint32_t size = round_up(image_size, FLASH_PAGE_SIZE);
    memset(lpt_input.image + image_size, 0xFF, size - image_size);
    uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(0u, round_up(image_size, FLASH_SECTOR_SIZE));
    flash_range_program(0u, lpt_input.image, size);
    restore_interrupts(irq);
    return memcmp((const void *)XIP_BASE, lpt_input.image, size) == 0 ? ST_OK : ST_BAD_VERIFY;
}

void lpt_flash(void) {
    g_host_lost = false;
    g_clock = false;
    wait_clock(false);
    acknowledge();

    uint32_t window = 0u;
    while (window != 0x564F5846u || g_clock) { /* "VOXF" */
        window = (window << 8) | receive_byte();
        if (g_host_lost) { return; }
    }
    send_byte(CHIP_ID);
    send_byte(PAGE_SHIFT);
    send_byte(LPT_IMAGE_KB);
    send_byte(CHIP_ID ^ PAGE_SHIFT ^ LPT_IMAGE_KB ^ 0xA5u);

    uint32_t image_size = 0u;
    uint8_t status = ST_BAD_RANGE;
    while (!g_host_lost) {
        uint8_t command = receive_byte();
        uint8_t argument = receive_without_ack();
        if (command == 'G' && argument == 'O') {
            if (status == ST_OK) { status = write_image(image_size); }
            acknowledge(); /* The host waits for this ACK during the flash write. */
            send_byte(status);
            if (status == ST_OK) { watchdog_reboot(0u, 0u, 0u); }
            return;
        }
        acknowledge();
        if (command == 'P') {
            status = receive_page(argument, &image_size);
            send_byte(status);
        }
    }
}

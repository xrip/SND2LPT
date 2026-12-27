/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_LPT_PROBE_H
#define SND2LPT_LPT_PROBE_H

#include "features.h"

/* Keep PCVX asserted. Changing only the data latch avoids clocking INIT. */
static int probe_wait(uint16_t port, uint8_t index, unsigned expected) {
    unsigned left = 16384;
    probe_out(port, index);
    while (left--) {
        if ((probe_in(port + 1) & 0x40u) == expected) return 1;
    }
    return 0;
}

static unsigned settled_ack(uint16_t port) {
    unsigned delay;
    for (delay = 0; delay < 32; ++delay) (void)probe_in(port + 1);
    return probe_in(port + 1) & 0x40u;
}

static uint16_t probe_word(uint16_t port, unsigned first) {
    unsigned bit;
    uint16_t value = 0;
    for (bit = 0; bit < 16; ++bit) {
        unsigned address = first + bit;
        if (first & S2L_INVERT) address = S2L_INVERT | ((address - 1u) & 31u);
        probe_out(port, address);
        if (settled_ack(port)) value |= 1u << bit;
    }
    return value;
}

static uint32_t probe_modes(uint16_t port) {
    uint16_t image = 0, chip = 0;
    /* Raise INIT with STROBE low to avoid a Tandy write. MIDI ignores F8. */
    probe_out(port, 0xF8);
    probe_out(port + 2, 0x0F);
    (void)settled_ack(port);
    probe_out(port, S2L_QUERY);
    probe_out(port + 2, 0x0E);
    /* ACK can start high in Tandy mode. Require both transitions. */
    if (probe_wait(port, S2L_QUERY, 0x40u) &&
        probe_wait(port, S2L_QUERY - 1, 0) &&
        probe_wait(port, S2L_QUERY, 0x40u)) {
        image = probe_word(port, 0x80);
        chip = probe_word(port, 0x90);
        if ((image ^ probe_word(port, S2L_INVERT)) != 0xFFFFu ||
            (chip ^ probe_word(port, S2L_INVERT | 0x10)) != 0xFFFFu) chip = 0;
    }
    /* Keep INIT high. Its falling edge writes CMS and OPL registers. */
    probe_out(port + 2, 0x0F);
    probe_out(port, 0);
    if ((chip & ~S2L_MODE_BITS) != S2L_CHIP_TAG || (image & ~S2L_MODE_BITS) != S2L_IMAGE_TAG ||
        (image & S2L_MODE_BITS & ~chip)) return 0;
    return ((uint32_t)(chip & S2L_MODE_BITS) << 16) | (image & S2L_MODE_BITS);
}

#endif

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "opl3_fast.h"

static opl3_fast_t chip;
static int16_t left[OPL2F_BLOCK_SAMPLES], right[OPL2F_BLOCK_SAMPLES];

static void write_reg(unsigned reg, unsigned value) {
    opl3_fast_write(&chip, reg, value);
}

static void enable_operator(unsigned slot) {
    write_reg(0x20 + slot, 0x21);
    write_reg(0x60 + slot, 0xF0);
    write_reg(0x80 + slot, 0x0F);
}

static int audible(const int16_t *samples) {
    for (unsigned i = 0; i < OPL2F_BLOCK_SAMPLES; ++i) {
        if (samples[i]) return 1;
    }
    return 0;
}

static void check_pair(unsigned pair, unsigned alg, unsigned op) {
    /* Isolate one operator. Only a carrier can reach the output on its own. */
    static const unsigned carriers[] = {8, 10, 9, 13};
    static const unsigned offsets[] = {0, 3, 8, 11};
    unsigned first = (pair / 3) * 0x100 + pair % 3;
    opl3_fast_reset(&chip);
    write_reg(0x105, 1);
    write_reg(0x104, 1u << pair);
    enable_operator(first + offsets[op]);
    write_reg(0xC0 + first, 0x20 | (alg >> 1));
    write_reg(0xC3 + first, 0x10 | (alg & 1));
    write_reg(0xA0 + first, 0x44);
    write_reg(0xB0 + first, 0x32);
    write_reg(0xB3 + first, 0); /* Only the first channel controls pitch and key. */
    opl3_fast_render16(&chip, left, right);
    assert(audible(left) == !!(carriers[alg] & (1u << op)));
    assert(!audible(right));
    write_reg(0xB0 + first, 0x12);
    for (unsigned i = 0; i < 16; ++i) opl3_fast_render16(&chip, left, right);
    assert(!audible(left) && !audible(right));
}

static void check_waves(void) {
    int16_t samples[8][256];
    for (unsigned wave = 0; wave < 8; ++wave) {
        opl3_fast_reset(&chip);
        write_reg(0x105, 1);
        enable_operator(3);
        write_reg(0xE3, wave);
        write_reg(0xC0, 0x30);
        write_reg(0xA0, 0x44);
        write_reg(0xB0, 0x32);
        for (unsigned i = 0; i < 256; i += OPL2F_BLOCK_SAMPLES) {
            opl3_fast_render16(&chip, left, right);
            assert(memcmp(left, right, sizeof left) == 0);
            memcpy(&samples[wave][i], left, sizeof left);
        }
        assert(audible(samples[wave]));
        for (unsigned j = 0; j < wave; ++j) {
            assert(memcmp(samples[j], samples[wave], sizeof samples[j]) != 0);
        }
    }
}

static void check_modes(void) {
    opl3_fast_reset(&chip);
    enable_operator(3);
    write_reg(0xC0, 0);
    write_reg(0xA0, 0x44);
    write_reg(0xB0, 0x32);
    opl3_fast_render16(&chip, left, right);
    assert(audible(left) && memcmp(left, right, sizeof left) == 0);

    write_reg(0x105, 1);
    write_reg(0xC0, 0);
    uint32_t phase = chip.bank[0].ch[0].op[1].phase;
    opl3_fast_render16(&chip, left, right);
    assert(!audible(left) && !audible(right));
    assert(phase != chip.bank[0].ch[0].op[1].phase);
    write_reg(0xC0, 0x10);
    opl3_fast_render16(&chip, left, right);
    assert(audible(left) && !audible(right));

    write_reg(0x105, 0);
    opl3_fast_render16(&chip, left, right);
    assert(audible(left) && memcmp(left, right, sizeof left) == 0);
}

static void check_rhythm(void) {
    opl3_fast_reset(&chip);
    write_reg(0x105, 1);
    enable_operator(19);
    write_reg(0xC6, 0x20);
    write_reg(0xA6, 0x44);
    write_reg(0xB6, 0x12);
    write_reg(0xBD, 0x30);
    opl3_fast_render16(&chip, left, right);
    assert(!audible(left) && audible(right));
}

int main(void) {
    opl3_init_waves();
    for (unsigned pair = 0; pair < 6; ++pair) {
        for (unsigned alg = 0; alg < 4; ++alg) {
            for (unsigned op = 0; op < 4; ++op) check_pair(pair, alg, op);
        }
    }
    check_waves();
    check_modes();
    check_rhythm();
    puts("PASS OPL3: six pairs, four algorithms, eight waveforms and rhythm routing");
    return 0;
}

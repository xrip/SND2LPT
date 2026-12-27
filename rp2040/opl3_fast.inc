/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Included by opl2_fast.c to share the envelope, vibrato and ARM mixer kernels. */
#include "opl3_fast.h"
#include <string.h>

/* Build waves 4..7 in SRAM. The DOS updater has a 64 KiB image limit. */
static uint16_t extra_waves[4][1024];

void opl3_init_waves(void) {
    for (unsigned i = 0; i < 1024; ++i) {
        unsigned x = (i & 0x80u) ? 255u - (i & 255u) : (i & 255u);
        uint16_t half = i < 512 ? logsin_wf[0][2 * x] : 0x1000u;
        extra_waves[0][i] = half | ((i & 0x300u) == 0x100u ? 0x8000u : 0u);
        extra_waves[1][i] = half;
        extra_waves[2][i] = i < 512 ? 0u : 0x8000u;
        extra_waves[3][i] = i < 512 ? i << 3 : 0x8000u | ((1023u - i) << 3);
    }
}

void opl3_fast_reset(opl3_fast_t *chip) {
    opl2_fast_reset(&chip->bank[0]);
    opl2_fast_reset(&chip->bank[1]);
    chip->bank[0].wfe = chip->bank[1].wfe = 1u;
    chip->address = 0;
    chip->stereo = chip->pairs = 0;
    memset(chip->route, 3, sizeof(chip->route));
}

static void set_pairs(opl3_fast_t *chip, unsigned pairs) {
    unsigned changed = chip->pairs ^ pairs;
    chip->pairs = pairs;
    for (unsigned i = 0; i < 6; ++i) {
        if (!(changed & (1u << i))) { continue; }
        opl2_fast_t *bank = &chip->bank[i / 3];
        unsigned c = i % 3;
        opl2f_ch_t *first = &bank->ch[c];
        opl2f_ch_t *second = &bank->ch[c + 3];
        if (pairs & (1u << i)) {
            ch_set_pitch(second, first->fnum, first->block, bank->nts);
        }
        for (unsigned op = 0; op < 2; ++op) {
            if ((pairs & (1u << i)) && first->op[op].key) {
                op_key_on(bank, c + 3, &second->op[op], 1u);
            } else {
                op_key_off(&second->op[op], 1u);
            }
        }
    }
}

void opl3_fast_write(opl3_fast_t *chip, uint16_t reg, uint8_t value) {
    if (reg == 0x105u) {
        chip->stereo = value & 1u;
        if (!chip->stereo) { set_pairs(chip, 0); }
        return;
    }
    if (reg == 0x104u) {
        set_pairs(chip, value & 0x3Fu);
        return;
    }
    unsigned high = (reg >> 8) & 1u;
    if (high && !chip->stereo) { return; }
    opl2_fast_t *bank = &chip->bank[high];
    uint8_t addr = (uint8_t)reg;
    if (addr == 1u) { return; } /* The YMF262 enables waveform selection at reset. */
    if (addr == 0xBDu || addr == 8u) {
        if (!high) {
            opl2_fast_write(bank, addr, value);
            chip->bank[1].nts = bank->nts;
            chip->bank[1].trem_shift = bank->trem_shift;
            chip->bank[1].vib_shift = bank->vib_shift;
        }
        return;
    }
    unsigned c = addr & 15u;
    if (addr >= 0xC0u && addr <= 0xC8u) {
        chip->route[high][c] = chip->stereo ? (value >> 4) & 3u : 3u;
    } else if (addr >= 0xE0u && chip->stereo) {
        int slot = k_ad_ch_op[addr & 31u];
        if (slot >= 0) {
            bank->ch[slot >> 1].op[slot & 1].wf_ptr =
                (value & 4u) ? extra_waves[value & 3u] : logsin_wf[value & 3u];
        }
        return;
    } else if (chip->stereo && addr >= 0xA0u && addr < 0xC0u && c < 6u) {
        /* A four-operator voice takes pitch and key state from the first channel. */
        if (chip->pairs & (1u << (high * 3 + c % 3))) {
            if (c >= 3) { return; }
            opl2_fast_write(bank, addr + 3u, value);
        }
    }
    opl2_fast_write(bank, addr, value);
}

static inline int32_t opl3_operator(opl2f_op_t *op, uint32_t env, uint32_t inc, int32_t mod) {
    uint32_t phase = (op->phase >> 9) + (uint32_t)mod;
    op->phase += inc;
    return op_lookup_op(op, phase, env);
}

static void render_pair16(opl2_fast_t *bank, unsigned c, int32_t *mix) {
    opl2f_ch_t *a = &bank->ch[c], *b = &bank->ch[c + 3];
    opl2f_op_t *ops[] = {&a->op[0], &a->op[1], &b->op[0], &b->op[1]};
    uint32_t env[4], inc[4];
    int32_t vibrato = vibrato_base(bank, a);
    unsigned active = 0;
    for (unsigned j = 0; j < 4; ++j) {
        opl2f_op_t *op = ops[j];
        env[j] = step_env_block(op, bank->trem_val);
        inc[j] = op->phase_inc;
        if (op->vib) { inc[j] += opl2_vib_delta(vibrato, op->mult); }
        active |= op->eg_state;
    }
    if (!active) {
        bank->active_mask &= ~(9u << c);
        return;
    }
    unsigned algorithm = (a->con << 1) | b->con;
    int32_t last = ops[0]->out, prev = ops[0]->prout;
    for (unsigned i = 0; i < OPL2F_BLOCK_SAMPLES; ++i) {
        int32_t feedback = a->fb ? (last + prev) >> (9u - a->fb) : 0;
        prev = last;
        last = opl3_operator(ops[0], env[0], inc[0], feedback);
        int32_t y = opl3_operator(ops[1], env[1], inc[1], a->con ? 0 : last);
        int32_t z = opl3_operator(ops[2], env[2], inc[2], algorithm == 1 ? 0 : y);
        int32_t out = opl3_operator(ops[3], env[3], inc[3], algorithm == 3 ? 0 : z);
        if (a->con) { out += last; }
        if (algorithm == 1) { out += y; }
        if (algorithm == 3) { out += z; }
        mix[i] += out;
    }
    ops[0]->out = last;
    ops[0]->prout = prev;
}

static int16_t opl3_clip(int32_t sample) {
    if (sample > INT16_MAX) { return INT16_MAX; }
    if (sample < INT16_MIN) { return INT16_MIN; }
    return (int16_t)sample;
}

void opl3_fast_render16(opl3_fast_t *chip, int16_t *left, int16_t *right) {
    if (!chip->stereo) {
        opl2_fast_render16(&chip->bank[0], left);
        memcpy(right, left, sizeof(*left) * OPL2F_BLOCK_SAMPLES);
        return;
    }
    /* Output masks 0..3 select muted, left, right or both. Muted voices still advance. */
    int32_t mix[4][OPL2F_BLOCK_SAMPLES] = {0};
    for (unsigned high = 0; high < 2; ++high) {
        opl2_fast_t *bank = &chip->bank[high];
        const uint8_t *route = chip->route[high];
        unsigned pairs = (chip->pairs >> (high * 3)) & 7u;
        advance_lfo(bank);
        unsigned active = bank->active_mask;
        if ((bank->rhy & 0x20u) && (active & 0x1C0u)) {
            render_rhythm16(bank, bank->trem_val, mix[route[6]], mix[route[7]], mix[route[8]]);
            active &= 0x3Fu;
        }
        for (unsigned c = 0; c < 3; ++c) {
            if ((pairs & (1u << c)) && (active & (9u << c))) {
                render_pair16(bank, c, mix[route[c + 3]]);
                active &= ~(9u << c);
            }
        }
        for (unsigned c = 0; active; ++c, active >>= 1) {
            if (active & 1u) { render_melodic16(bank, c, mix[route[c]]); }
        }
    }
    for (unsigned i = 0; i < OPL2F_BLOCK_SAMPLES; ++i) {
        left[i] = opl3_clip(mix[1][i] + mix[3][i]);
        right[i] = opl3_clip(mix[2][i] + mix[3][i]);
    }
}

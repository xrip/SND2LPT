/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Dual AY8930 (Covox Sound Master + Dual AY-3-8910) synthesizer at 32 kHz. */

#include <stddef.h>
#include "ay_synth.h"

extern void *memset(void *dst, int c, size_t n);

/* AY internal clock = AY_CLOCK_HZ / 8 -> fractional ticks per AY_SAMPLE_RATE sample. */
#define AY_STEP_Q16 ((uint32_t)((((uint64_t)AY_CLOCK_HZ << 16) + (4u * AY_SAMPLE_RATE)) / (8u * AY_SAMPLE_RATE)))

/* MAME AY8930 expanded-mode duty cycles (3.125% to 96.875%). */
static const uint32_t k_ay_duty[9] = {
    0x80000000u, 0xC0000000u, 0xF0000000u, 0xFF000000u,
    0xFFFF0000u, 0xFFFFFF00u, 0xFFFFFFF0u, 0xFFFFFFFCu,
    0xFFFFFFFEu
};

/* MAME YM2149/AY8930 16-step and 32-step resistor-ladder volume tables (0..4095). */
static const uint16_t k_ay_vol16[16] = {
       0u,   27u,   48u,   69u,  102u,  139u,  201u,  271u,
     392u,  529u,  764u, 1028u, 1496u, 2035u, 2991u, 4095u
};

static const uint16_t k_ay_vol32[32] = {
       0u,    8u,   19u,   35u,   45u,   56u,   66u,   77u,
      92u,  110u,  127u,  146u,  175u,  209u,  241u,  278u,
     334u,  399u,  463u,  537u,  644u,  770u,  894u, 1034u,
    1250u, 1502u, 1756u, 2039u, 2490u, 2994u, 3533u, 4095u
};

static inline uint32_t ay_is_expanded(const ay8930_chip_t *c) {
    return (c->mode & 0x0Eu) == 0x0Au;
}

static inline int16_t ay_sat_s16(int32_t x) {
    if (x > 32767) { return 32767; }
    if (x < -32768) { return -32768; }
    return (int16_t)x;
}

/* Update Covox Sound Master Chip 0 stereo routing from AY Port A (R14) and Port B (R15). */
static void csm_update_routing(ay8930_chip_t *c) {
    uint8_t a = (c->regs[7] & 0x40u) ? c->regs[14] : 0x88u;
    uint8_t b = (c->regs[7] & 0x80u) ? c->regs[15] : 0xF0u;
    uint8_t vl = a & 0x0Fu;
    uint8_t vr = (uint8_t)(a >> 4);

    c->pan_l[0] = (b & 0x10u) ? vl : 0u;
    c->pan_r[0] = vr;
    c->pan_l[1] = vl;
    c->pan_r[1] = (b & 0x10u) ? vr : 0u;
    c->pan_l[2] = (b & 0x80u) ? vl : 0u;
    c->pan_r[2] = (b & 0x80u) ? vr : 0u;
}

static void ay_env_set_shape(ay_env_t *e, uint8_t shape) {
    e->attack = (shape & 0x04u) ? 0x1Fu : 0x00u;
    if ((shape & 0x08u) == 0u) {
        e->hold = 1u;
        e->alt = e->attack;
    } else {
        e->hold = shape & 0x01u;
        e->alt = shape & 0x02u;
    }
    e->step = 31;
    e->holding = 0u;
    e->vol = (uint8_t)(31u ^ e->attack);
}

static void ay_chip_init(ay8930_chip_t *c, uint8_t is_csm) {
    c->rng = 1u;
    for (uint32_t i = 0u; i < 3u; ++i) {
        c->tone[i].duty = 4u;
    }
    if (is_csm) {
        c->regs[15] = 0xE0u;
        csm_update_routing(c);
    } else {
        c->pan_l[0] = 12u; c->pan_r[0] = 4u;
        c->pan_l[1] = 8u;  c->pan_r[1] = 8u;
        c->pan_l[2] = 4u;  c->pan_r[2] = 12u;
    }
}

void ay_synth_reset(ay_synth_t *s) {
    memset(s, 0, sizeof(*s));
    ay_chip_init(&s->chip[0], 1u);
    ay_chip_init(&s->chip[1], 0u);
    s->pcm_sample = 0x80u;
}

static void ay_write_reg(ay8930_chip_t *c, uint8_t r, uint8_t v, uint8_t is_csm) {
    if ((r & 0x0Fu) == 13u) {
        r = 13u;
    }
    c->regs[r] = v;

    switch (r) {
    case 0u:
    case 1u:
    case 2u:
    case 3u:
    case 4u:
    case 5u: {
        uint8_t ch = (uint8_t)(r >> 1);
        uint8_t hi = (uint8_t)(c->regs[(ch << 1) + 1u] & (ay_is_expanded(c) ? 0xFFu : 0x0Fu));
        c->tone[ch].period = (uint16_t)(c->regs[ch << 1] | ((uint16_t)hi << 8));
        break;
    }
    case 7u:
    case 14u:
    case 15u:
        if (is_csm) {
            csm_update_routing(c);
        }
        break;
    case 11u:
    case 12u:
        c->env[0].period = (uint16_t)(c->regs[11] | ((uint16_t)c->regs[12] << 8));
        break;
    case 13u: {
        uint32_t old_exp = ay_is_expanded(c);
        c->mode = (uint8_t)((v >> 4) & 0x0Fu);
        uint32_t new_exp = ay_is_expanded(c);
        if (old_exp != new_exp) {
            for (uint8_t i = 0u; i < 13u; ++i) {
                ay_write_reg(c, i, 0u, is_csm);
                ay_write_reg(c, (uint8_t)(i + 16u), 0u, is_csm);
            }
            c->regs[13] = v;
        }
        ay_env_set_shape(&c->env[0], v & 0x0Fu);
        break;
    }
    case 16u:
    case 17u:
    case 18u:
    case 19u: {
        uint8_t base = (uint8_t)(r & 0xFEu);
        c->env[1u + ((r - 16u) >> 1)].period = (uint16_t)(c->regs[base] | ((uint16_t)c->regs[base + 1u] << 8));
        break;
    }
    case 20u:
    case 21u:
        ay_env_set_shape(&c->env[1u + (r - 20u)], v & 0x0Fu);
        break;
    case 22u:
    case 23u:
    case 24u: {
        uint8_t d = v & 0x0Fu;
        c->tone[r - 22u].duty = (d > 8u) ? 8u : d;
        break;
    }
    default:
        break;
    }
}

void ay_synth_write(ay_synth_t *s, uint8_t chip_idx, uint8_t is_data, uint8_t val) {
    ay8930_chip_t *c = &s->chip[chip_idx & 1u];
    c->active = 1u;
    if (!is_data) {
        c->index = val;
        return;
    }
    if (c->index > 15u) {
        return;
    }
    uint8_t bank = (ay_is_expanded(c) && (c->mode & 1u) != 0u) ? 16u : 0u;
    ay_write_reg(c, (uint8_t)(bank + c->index), val, (uint8_t)((chip_idx & 1u) == 0u));
}

void ay_synth_write_dac(ay_synth_t *s, uint8_t sample) {
    s->pcm_sample = sample;
}

static inline void ay_rng_tick(ay8930_chip_t *c) {
    uint32_t r = c->rng;
    c->rng = (r >> 1) | (((r ^ (r >> 2)) & 1u) << 16);
}

__attribute__((section(".ramfunc"), noinline))
static void ay_step_env(ay_env_t *e, uint32_t ticks) {
    if (e->holding != 0u) {
        return;
    }
    uint32_t cnt = e->count + ticks;
    uint32_t per = (e->period == 0u) ? 1u : (uint32_t)e->period;
    if (cnt < per) {
        e->count = cnt;
        return;
    }
    do {
        cnt -= per;
        e->step--;
        if (e->step < 0) {
            if (e->hold != 0u) {
                if (e->alt != 0u) {
                    e->attack ^= 0x1Fu;
                }
                e->holding = 1u;
                e->step = 0;
                cnt = 0u;
                break;
            }
            if (e->alt != 0u && ((uint32_t)e->step & 0x20u) != 0u) {
                e->attack ^= 0x1Fu;
            }
            e->step &= 0x1F;
        }
    } while (cnt >= per);
    e->count = cnt;
    e->vol = (uint8_t)((uint32_t)e->step ^ e->attack);
}

/* Advance one AY8930 chip by ticks internal cycles and return packed [R:16|L:16]. */
__attribute__((section(".ramfunc"), noinline))
static uint32_t ay_chip_step_mix(ay8930_chip_t *c, uint32_t ticks) {
    uint32_t expanded = ay_is_expanded(c);

    uint32_t nper = expanded ? (uint32_t)c->regs[6] : (uint32_t)(c->regs[6] & 0x1Fu);
    if (nper == 0u) {
        nper = 1u;
    }
    uint32_t ncnt = (uint32_t)c->noise_cnt + ticks;
    if (ncnt >= nper) {
        do {
            ncnt -= nper;
            c->noise_pre ^= 1u;
            if (expanded) {
                uint32_t thresh = (c->rng & (uint32_t)c->regs[25]) | (uint32_t)c->regs[26];
                if (++c->noise_val >= thresh) {
                    c->noise_val = 0u;
                    c->noise_out ^= 1u;
                    ay_rng_tick(c);
                }
            } else if (c->noise_pre == 0u) {
                ay_rng_tick(c);
            }
        } while (ncnt >= nper);
    }
    c->noise_cnt = (uint16_t)ncnt;

    ay_step_env(&c->env[0], ticks);
    if (expanded) {
        ay_step_env(&c->env[1], ticks);
        ay_step_env(&c->env[2], ticks);
    }

    uint32_t tone_inc = expanded ? (ticks << 4) : ticks;
    uint32_t n_out = expanded ? (uint32_t)(c->noise_out & 1u) : (uint32_t)(c->rng & 1u);
    uint32_t mix_reg = c->regs[7];
    uint32_t sum_l = 0u;
    uint32_t sum_r = 0u;

    for (uint32_t ch = 0u; ch < 3u; ++ch) {
        ay_tone_t *t = &c->tone[ch];
        uint32_t cnt = t->count + tone_inc;
        uint32_t per = (t->period == 0u) ? 1u : (uint32_t)t->period;
        if (cnt >= per) {
            uint32_t dpos = t->duty_pos;
            do {
                cnt -= per;
                dpos = (dpos - 1u) & 0x1Fu;
            } while (cnt >= per);
            t->duty_pos = (uint8_t)dpos;
            t->output = expanded
                ? (uint8_t)((k_ay_duty[t->duty] >> dpos) & 1u)
                : (uint8_t)(dpos & 1u);
        }
        t->count = cnt;

        uint32_t en = ((uint32_t)t->output | ((mix_reg >> ch) & 1u)) &
                      (n_out | ((mix_reg >> (ch + 3u)) & 1u));
        if (en != 0u) {
            uint32_t vreg = c->regs[8u + ch];
            uint32_t amp;
            if (expanded) {
                uint32_t lvl = (vreg & 0x20u) ? (uint32_t)c->env[ch].vol : (vreg & 0x1Fu);
                amp = k_ay_vol32[lvl];
            } else {
                uint32_t lvl = (vreg & 0x10u) ? ((uint32_t)c->env[0].vol >> 1) : (vreg & 0x0Fu);
                amp = k_ay_vol16[lvl];
            }
            sum_l += (amp * (uint32_t)c->pan_l[ch]) >> 3;
            sum_r += (amp * (uint32_t)c->pan_r[ch]) >> 3;
        }
    }

    return (sum_r << 16) | (sum_l & 0xFFFFu);
}

void ay_synth_sample(ay_synth_t *s, int16_t *out_l, int16_t *out_r) {
    s->tick_frac += AY_STEP_Q16;
    uint32_t ticks = s->tick_frac >> 16;
    s->tick_frac &= 0xFFFFu;

    uint32_t packed = 0u;
    if (s->chip[0].active) {
        packed = ay_chip_step_mix(&s->chip[0], ticks);
    }
    if (s->chip[1].active) {
        packed += ay_chip_step_mix(&s->chip[1], ticks);
    }

    int32_t raw_l = (int32_t)(packed & 0xFFFFu);
    int32_t raw_r = (int32_t)(packed >> 16);

    /* Remove unipolar AY DC bias (fc ~ 5.0 Hz at 32 kHz). */
    s->dc_l += ((raw_l << 10) - s->dc_l) >> 10;
    s->dc_r += ((raw_r << 10) - s->dc_r) >> 10;

    int32_t dac = ((int32_t)s->pcm_sample - 128) * 96;
    *out_l = ay_sat_s16((raw_l - (s->dc_l >> 10)) + dac);
    *out_r = ay_sat_s16((raw_r - (s->dc_r >> 10)) + dac);
}

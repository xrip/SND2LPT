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
const uint16_t k_ay_vol16[16] = {
       0u,   27u,   48u,   69u,  102u,  139u,  201u,  271u,
     392u,  529u,  764u, 1028u, 1496u, 2035u, 2991u, 4095u
};

const uint16_t k_ay_vol32[32] = {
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

#ifndef __arm__
static inline uint32_t ay_mul4(uint32_t a, uint32_t b) {
    uint32_t acc = 0u;
    if (b & 1u) { acc += a; }
    if (b & 2u) { acc += a << 1; }
    if (b & 4u) { acc += a << 2; }
    if (b & 8u) { acc += a << 3; }
    return acc;
}
#endif

static inline uint32_t ay_scale_pan(uint32_t amp, uint32_t pan) {
#ifdef __arm__
    return ((amp * (pan & 0x000F000Fu)) >> 3) & 0x1FFF1FFFu;
#else
    return ((ay_mul4(amp, pan >> 16) >> 3) << 16) | (ay_mul4(amp, pan) >> 3);
#endif
}

/* Bit 31 marks envelope channels. Only those need a multiply at sample time. */
static void update_mix(ay8930_chip_t *c, unsigned ch) {
    uint32_t pan = c->pan_l[ch] | ((uint32_t)c->pan_r[ch] << 16);
    unsigned reg = c->regs[8u + ch];
    unsigned envelope = ay_is_expanded(c) ? 32u : 16u;
    if (reg & envelope) {
        c->mix[ch] = pan | 0x80000000u;
    } else {
        uint32_t amp = ay_is_expanded(c) ? k_ay_vol32[reg & 31u] : k_ay_vol16[reg & 15u];
        c->mix[ch] = ay_scale_pan(amp, pan);
    }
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
    for (unsigned ch = 0; ch < 3; ++ch) {
        update_mix(c, ch);
    }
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
        c->waveform[i] = 0xAAAAAAAAu;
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

#if defined(__arm__) || defined(AY_REFERENCE)
/* Store ceil(65536 / period) - 1 so period one fits in 16 bits.
 * For cnt < 256 and period <= 112, rounding the Q16 reciprocal up
 * adds less than 1/period to the quotient. Truncation is exact. */
#define AY_RECIP(n) (65535u / (n))
#define AY_RECIP8(n) AY_RECIP(n), AY_RECIP(n+1), AY_RECIP(n+2), AY_RECIP(n+3), \
                     AY_RECIP(n+4), AY_RECIP(n+5), AY_RECIP(n+6), AY_RECIP(n+7)
const uint16_t k_ay_recip[] = {
    65535u, 65535u, AY_RECIP(2), AY_RECIP(3), AY_RECIP(4), AY_RECIP(5), AY_RECIP(6), AY_RECIP(7),
    AY_RECIP8(8), AY_RECIP8(16), AY_RECIP8(24), AY_RECIP8(32), AY_RECIP8(40),
    AY_RECIP8(48), AY_RECIP8(56), AY_RECIP8(64), AY_RECIP8(72), AY_RECIP8(80),
    AY_RECIP8(88), AY_RECIP8(96), AY_RECIP8(104), AY_RECIP(112)
};
#undef AY_RECIP8
#undef AY_RECIP
#endif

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
        uint16_t period = (uint16_t)(c->regs[ch << 1] | ((uint16_t)hi << 8));
        c->tone[ch].period = period;
#if defined(__arm__) || defined(AY_REFERENCE)
        c->tone[ch].reciprocal = period <= 112u ? (uint16_t)(k_ay_recip[period] + 1u) : 0u;
#endif
        break;
    }
    case 8u:
    case 9u:
    case 10u:
        update_mix(c, r - 8u);
        break;
    case 7u:
    case 14u:
    case 15u:
        /* An input port affects routing only when R7 switches it to output. */
        if (is_csm && (r == 7u || (c->regs[7] & (r == 14u ? 0x40u : 0x80u)))) {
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
        unsigned ch = r - 22u;
        c->tone[ch].duty = (d > 8u) ? 8u : d;
        /* A mode change also writes R22..R24. Compatibility uses the phase low bit. */
        c->waveform[ch] = ay_is_expanded(c) ? k_ay_duty[c->tone[ch].duty] : 0xAAAAAAAAu;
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

#if !defined(__arm__) || defined(AY_REFERENCE)
static inline uint32_t ay_divmod(uint32_t *cnt_io, uint32_t period) {
    uint32_t cnt = *cnt_io;
    if (cnt < (period << 1)) {
        *cnt_io = cnt - period;
        return 1u;
    }
    if (period == 1u) {
        *cnt_io = 0u;
        return cnt;
    }
    /* Binary shift-subtract returns quotient and remainder with no MUL or DIV. */
    uint32_t q = 0u;
    uint32_t bit = 1u;
    uint32_t d = period;
    uint32_t half = cnt >> 1;
    while (d <= half) {
        d <<= 1;
        bit <<= 1;
    }
    while (bit != 0u) {
        if (cnt >= d) {
            cnt -= d;
            q |= bit;
        }
        d >>= 1;
        bit >>= 1;
    }
    *cnt_io = cnt;
    return q;
}

static inline uint32_t ay_steps(uint32_t cnt, uint32_t period) {
    return ay_divmod(&cnt, period);
}

#ifdef __arm__
__attribute__((section(".ramfunc"), noinline))
#else
__attribute__((noinline))
#endif
static void ay_step_env(ay_env_t *e, uint32_t ticks) {
    uint32_t cnt = e->count + ticks;
    uint32_t per = (e->period == 0u) ? 1u : (uint32_t)e->period;
    if (cnt < per) {
        e->count = cnt;
        return;
    }
    uint32_t steps = ay_divmod(&cnt, per);
    uint32_t phase = (uint32_t)e->step - steps;
    if (e->hold && steps > (uint32_t)e->step) {
        e->holding = 1u;
        e->count = 0u;
        phase = 32u; /* A held envelope crosses exactly one boundary. */
    } else {
        e->count = cnt;
    }
    if (e->alt && (phase & 32u)) {
        e->attack ^= 31u;
    }
    e->step = (int8_t)(phase & 31u);
    e->vol = (uint8_t)((uint32_t)e->step ^ e->attack);
}

#else
_Static_assert(sizeof(ay_tone_t) == 12 && offsetof(ay_tone_t, count) == 0 &&
               offsetof(ay_tone_t, period) == 4 && offsetof(ay_tone_t, duty_pos) == 6 &&
               offsetof(ay_tone_t, output) == 7 && offsetof(ay_tone_t, reciprocal) == 10,
               "AY tone layout");
_Static_assert(sizeof(ay_env_t) == 12 && offsetof(ay_env_t, count) == 0 &&
               offsetof(ay_env_t, period) == 4 && offsetof(ay_env_t, step) == 6 &&
               offsetof(ay_env_t, vol) == 7 && offsetof(ay_env_t, hold) == 8 &&
               offsetof(ay_env_t, alt) == 9 && offsetof(ay_env_t, attack) == 10 &&
               offsetof(ay_env_t, holding) == 11, "AY envelope layout");
_Static_assert(offsetof(ay8930_chip_t, env[0].vol) == 43 &&
               offsetof(ay8930_chip_t, rng) == 72 &&
               offsetof(ay8930_chip_t, regs) == 76 &&
               offsetof(ay8930_chip_t, noise_cnt) == 108 &&
               offsetof(ay8930_chip_t, mode) == 111 &&
               offsetof(ay8930_chip_t, noise_out) == 113 &&
               offsetof(ay8930_chip_t, noise_val) == 114 &&
               offsetof(ay8930_chip_t, noise_pre) == 115 &&
               offsetof(ay8930_chip_t, mix) == 124 &&
               offsetof(ay8930_chip_t, waveform) == 136, "AY chip layout");
_Static_assert(AY_STEP_Q16 >= 65536u && AY_STEP_Q16 <= 7u * 65536u, "AY tick range");
extern uint32_t ay_chip_step_m0(ay8930_chip_t *chip, uint32_t ticks);
#endif

#if !defined(__arm__) || defined(AY_REFERENCE)
/* Advance one AY8930 chip by ticks internal cycles and return packed [R:16|L:16]. */
static uint32_t ay_chip_step_mix(ay8930_chip_t *c, uint32_t ticks) {
    uint32_t expanded = ay_is_expanded(c);

    uint32_t nper = expanded ? (uint32_t)c->regs[6] : (uint32_t)(c->regs[6] & 0x1Fu);
    if (nper == 0u) {
        nper = 1u;
    }
    uint32_t ncnt = (uint32_t)c->noise_cnt + ticks;
    if (nper == 1u && ncnt <= 15u &&
        (!expanded || (c->regs[25] | c->regs[26]) <= 1u)) {
        /* Compatibility mode clocks the LFSR on every second noise tick.
         * Expanded mode clocks it on every tick when the threshold is 0 or 1. */
        uint32_t shifts = expanded ? ncnt : (ncnt + c->noise_pre) >> 1;
        c->noise_pre ^= ncnt & 1u;
        if (expanded) {
            c->noise_out ^= ncnt & 1u;
            c->noise_val = 0u;
        }
        /* Up to 15 feedback bits use only the original 17-bit state and bit-2 tap. */
        uint32_t r = c->rng;
        uint32_t feedback = (r ^ (r >> 2)) & ((1u << shifts) - 1u);
        c->rng = (r >> shifts) | (feedback << (17u - shifts));
        ncnt = 0u;
    } else if (ncnt >= nper) {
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

    uint32_t noise = expanded ? c->noise_out : (c->rng & 1u);
    /* Bits 0 and 3 gate tone and noise for the current channel. */
    uint32_t mixer = c->regs[7] | (noise ? 0x38u : 0u);
    for (unsigned ch = 0; ch < (expanded ? 3u : 1u); ++ch) {
        ay_env_t *e = &c->env[ch];
        if (!e->holding) {
            ay_step_env(e, ticks);
        }
    }

    uint32_t increment = expanded ? (ticks << 4) : ticks;
    uint32_t sum = 0u;

    for (uint32_t ch = 0u; ch < 3u; ++ch, mixer >>= 1) {
        ay_tone_t *t = &c->tone[ch];
        uint32_t cnt = t->count + increment;
        uint32_t per = t->period ? t->period : 1u;
        if (cnt >= per) {
            uint32_t steps = ay_divmod(&cnt, per);
            uint32_t dpos = (t->duty_pos - steps) & 31u;
            t->duty_pos = (uint8_t)dpos;
            t->output = (uint8_t)((c->waveform[ch] >> dpos) & 1u);
        }
        t->count = cnt;

        if (((mixer | t->output) & 9u) != 9u) {
            continue;
        }
        uint32_t m = c->mix[ch];
        if ((m & 0x80000000u) == 0u) {
            sum += m;
        } else {
            uint32_t amp = expanded
                ? k_ay_vol32[c->env[ch].vol]
                : k_ay_vol16[c->env[0].vol >> 1];
            sum += ay_scale_pan(amp, m);
        }
    }

    return sum;
}
#endif

#if defined(__arm__) && !defined(AY_REFERENCE)
__attribute__((section(".ramfunc")))
#endif
void ay_synth_sample(ay_synth_t *s, int16_t *out_l, int16_t *out_r) {
    s->tick_frac += AY_STEP_Q16;
    uint32_t ticks = s->tick_frac >> 16;
    s->tick_frac &= 0xFFFFu;

    uint32_t packed = 0u;
    if (s->chip[0].active) {
#if defined(__arm__) && !defined(AY_REFERENCE)
        packed = ay_chip_step_m0(&s->chip[0], ticks);
#else
        packed = ay_chip_step_mix(&s->chip[0], ticks);
#endif
    }
    if (s->chip[1].active) {
#if defined(__arm__) && !defined(AY_REFERENCE)
        packed += ay_chip_step_m0(&s->chip[1], ticks);
#else
        packed += ay_chip_step_mix(&s->chip[1], ticks);
#endif
    }

    int32_t raw_l = (int32_t)(packed & 0xFFFFu);
    int32_t raw_r = (int32_t)(packed >> 16);

    /* Remove unipolar AY DC bias (fc ~ 5.0 Hz at 32 kHz). */
    s->dc_l += ((raw_l << 10) - s->dc_l) >> 10;
    s->dc_r += ((raw_r << 10) - s->dc_r) >> 10;

    int32_t pcm = (int32_t)s->pcm_sample - 128;
    int32_t dac = (pcm << 6) + (pcm << 5);
    *out_l = ay_sat_s16((raw_l - (s->dc_l >> 10)) + dac);
    *out_r = ay_sat_s16((raw_r - (s->dc_r >> 10)) + dac);
}

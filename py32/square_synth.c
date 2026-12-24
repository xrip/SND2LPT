/*
 * Pure-C fixed-point Tandy SN76489 (NCR8496) and CMS 2x SAA1099 synthesizers.
 * Derived from Aaron Giles' BSD-3-clause square.cpp (DREAMM / PicoGUS / picovox).
 */

#include <stddef.h>
#include "square_synth.h"
#include "py32vox_config.h"

extern void *memset(void *dst, int c, size_t n);

/* ---------------- Tandy SN76489 / NCR8496 ---------------- */

#define TANDY_FRAC_BITS  28u
#define TANDY_FRAC_ONE   (1u << TANDY_FRAC_BITS)
#define TANDY_FRAC_HALF  (TANDY_FRAC_ONE >> 1)
#define TANDY_PRNG_INIT  0x4000u

/* ((3579545 / 32) << 28) / 48000 = 625674615 (exact 32-bit numerator, avoids 64-bit div). */
#define TANDY_STEP_NUM   ((uint32_t)((((uint64_t)(3579545u / 32u)) << TANDY_FRAC_BITS) / PY32VOX_SYNTH_RATE_HZ))

static const int16_t k_tandy_vol[16] = {
    8191, 6506, 5168, 4105, 3261, 2590, 2057, 1634,
    1298, 1031,  819,  651,  517,  411,  326,    0
};

static uint32_t tandy_step_from_div(uint16_t divisor) {
    uint32_t d = (divisor != 0u) ? (uint32_t)divisor : 0x400u;
    return TANDY_STEP_NUM / d;
}

void tandy_synth_reset(tandy_synth_t *s) {
    memset(s, 0, sizeof(*s));
    s->prng = TANDY_PRNG_INIT;
    uint32_t def_tone = tandy_step_from_div(0u);
    s->voice[0].step = def_tone;
    s->voice[1].step = def_tone;
    s->voice[2].step = def_tone;
    s->voice[3].step = tandy_step_from_div(16u);
}

void tandy_synth_write(tandy_synth_t *s, uint8_t data) {
    uint8_t reg;
    if (data & 0x80u) {
        reg = (data >> 4) & 7u;
        s->last_reg = reg;
    } else {
        reg = s->last_reg;
    }

    uint8_t chan = (reg >> 1) & 3u;
    tandy_voice_t *v = &s->voice[chan];

    switch (reg) {
    case 0u:
    case 2u:
    case 4u:
        if (data & 0x80u) {
            v->rawfreq = (uint16_t)((v->rawfreq & 0x3F0u) | (data & 0x0Fu));
        } else {
            v->rawfreq = (uint16_t)((v->rawfreq & 0x00Fu) | ((uint16_t)(data & 0x3Fu) << 4));
        }
        v->step = tandy_step_from_div(v->rawfreq);
        if (chan == 2u && (s->noise_control & 3u) == 3u) {
            s->voice[3].step = v->step;
        }
        break;

    case 1u:
    case 3u:
    case 5u:
    case 7u:
        v->volume = k_tandy_vol[data & 0x0Fu];
        break;

    case 6u:
        /* NCR 8496 resets LFSR only when white/periodic mode bit 2 changes. */
        if ((data ^ s->noise_control) & 0x04u) {
            s->prng = TANDY_PRNG_INIT;
        }
        s->noise_control = data & 0x07u;
        if ((s->noise_control & 3u) == 3u) {
            v->step = s->voice[2].step;
        } else {
            v->step = tandy_step_from_div((uint16_t)(16u << (s->noise_control & 3u)));
        }
        break;
    }
}

int16_t tandy_synth_sample(tandy_synth_t *s) {
    int32_t acc = 0;

    /* Hold ultrasonic divisors (1..4, >= 24 kHz) high for 4-bit volume-DAC speech. */
    for (uint32_t i = 0u; i < 3u; ++i) {
        uint32_t step = s->voice[i].step;
        if (step >= TANDY_FRAC_HALF) {
            acc += s->voice[i].volume;
        } else {
            s->voice[i].pos += step;
            if (s->voice[i].pos & TANDY_FRAC_HALF) {
                acc += s->voice[i].volume;
            }
        }
    }

    s->voice[3].pos += s->voice[3].step;
    while (s->voice[3].pos >= TANDY_FRAC_ONE) {
        s->voice[3].pos -= TANDY_FRAC_ONE;
        uint16_t p = s->prng;
        if ((s->noise_control & 4u) == 0u) {
            s->prng = (uint16_t)((p >> 1) | ((p & 1u) << 14));
        } else {
            s->prng = (uint16_t)((p >> 1) | (((p ^ (~p >> 4)) & 1u) << 14));
        }
    }
    if (s->prng & 1u) {
        acc += s->voice[3].volume;
    }

    /* Center unipolar [0..32764] sum around zero for signed 16-bit PCM. */
    return (int16_t)(16384 - acc);
}

/* ---------------- CMS / GameBlaster (2x SAA1099) ---------------- */

#define SAA_FRAC_BITS   24u
#define SAA_FRAC_ONE    (1u << SAA_FRAC_BITS)
#define SAA_PRNG_INIT   0xFFFFFu

/* ((14318181 / 4) << 24) / 48000 = 1251349317 (exact 32-bit numerator). */
#define SAA_STEP_NUM    ((uint32_t)((((uint64_t)(14318181u / 4u)) << SAA_FRAC_BITS) / PY32VOX_SYNTH_RATE_HZ))

static const uint8_t k_saa_env[8][32] = {
    {  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15, 15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15 },
    { 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15 },
};

static uint32_t saa_voice_step(const saa_voice_t *v) {
    uint32_t base = SAA_STEP_NUM / (511u - (uint32_t)v->frequency);
    return base >> (8u - (uint32_t)(v->octave & 7u));
}

static uint32_t saa_noise_step(const saa1099_t *s, uint32_t gen) {
    uint8_t f = s->noise[gen].frequency;
    if (f != 3u) {
        return SAA_STEP_NUM / (128u << f);
    }
    return s->voice[gen * 3u].step << 1;
}

static void saa_reset(saa1099_t *s) {
    memset(s, 0, sizeof(*s));
    s->noise[0].prng = SAA_PRNG_INIT;
    s->noise[1].prng = SAA_PRNG_INIT;
    uint32_t def_voice = saa_voice_step(&s->voice[0]);
    for (uint32_t i = 0u; i < 6u; ++i) {
        s->voice[i].step = def_voice;
    }
    s->noise[0].step = saa_noise_step(s, 0u);
    s->noise[1].step = saa_noise_step(s, 1u);
}

static inline void saa_env_tick(saa_env_t *e) {
    if (e->step >= 32u) {
        return;
    }
    uint32_t inc = (e->type & 0x10u) ? 2u : 1u;
    uint32_t next = (uint32_t)e->step + inc;
    uint8_t mode = (e->type >> 1) & 7u;
    if ((mode & 1u) == 0u) {
        e->step = (next >= 32u) ? 32u : (uint8_t)next;
    } else {
        e->step = (uint8_t)(next & 31u);
    }
}

static inline void saa_env_step_internal(saa_env_t *e, uint32_t voice_step) {
    if ((e->type & 0xA0u) == 0x80u) {
        e->frac += voice_step << 1;
        if (e->frac >= SAA_FRAC_ONE) {
            e->frac -= SAA_FRAC_ONE;
            saa_env_tick(e);
        }
    }
}

static void saa_write_reg(saa1099_t *s, uint8_t reg, uint8_t data) {
    switch (reg) {
    case 0x00u: case 0x01u: case 0x02u: case 0x03u: case 0x04u: case 0x05u: {
        uint8_t ch = reg & 7u;
        s->voice[ch].lvolume = (int16_t)((uint32_t)(data & 0x0Fu) << 8);
        s->voice[ch].rvolume = (int16_t)((uint32_t)((data >> 4) & 0x0Fu) << 8);
        break;
    }
    case 0x08u: case 0x09u: case 0x0Au: case 0x0Bu: case 0x0Cu: case 0x0Du: {
        uint8_t ch = reg & 7u;
        s->voice[ch].frequency = data;
        s->voice[ch].step = saa_voice_step(&s->voice[ch]);
        if (ch == 0u && s->noise[0].frequency == 3u) {
            s->noise[0].step = saa_noise_step(s, 0u);
        }
        if (ch == 3u && s->noise[1].frequency == 3u) {
            s->noise[1].step = saa_noise_step(s, 1u);
        }
        break;
    }
    case 0x10u: case 0x11u: case 0x12u: {
        uint8_t ch = (uint8_t)(2u * (reg & 3u));
        s->voice[ch].octave = data & 0x0Fu;
        s->voice[ch].step = saa_voice_step(&s->voice[ch]);
        if (ch == 0u && s->noise[0].frequency == 3u) {
            s->noise[0].step = saa_noise_step(s, 0u);
        }
        ch++;
        s->voice[ch].octave = (data >> 4) & 0x0Fu;
        s->voice[ch].step = saa_voice_step(&s->voice[ch]);
        if (ch == 3u && s->noise[1].frequency == 3u) {
            s->noise[1].step = saa_noise_step(s, 1u);
        }
        break;
    }
    case 0x14u:
        for (uint32_t i = 0u; i < 6u; ++i) {
            s->voice[i].enable = (data >> i) & 1u;
        }
        break;
    case 0x15u:
        for (uint32_t i = 0u; i < 6u; ++i) {
            s->voice[i].noise = (data >> i) & 1u;
        }
        break;
    case 0x16u:
        s->noise[0].frequency = data & 3u;
        s->noise[0].step = saa_noise_step(s, 0u);
        s->noise[1].frequency = (data >> 4) & 3u;
        s->noise[1].step = saa_noise_step(s, 1u);
        break;
    case 0x18u:
    case 0x19u: {
        uint8_t ch = reg & 1u;
        s->env[ch].type = data;
        s->env[ch].step = 0u;
        s->env[ch].frac = 0u;
        break;
    }
    case 0x1Cu:
        s->enable = data & 1u;
        s->sync = (data >> 1) & 1u;
        if (s->sync) {
            for (uint32_t i = 0u; i < 6u; ++i) {
                s->voice[i].pos = 0u;
            }
            s->noise[0].pos = 0u;
            s->noise[1].pos = 0u;
            s->env[0].frac = 0u;
            s->env[1].frac = 0u;
        }
        break;
    default:
        break;
    }
}

static inline void saa_add_voice(saa1099_t *s, uint32_t idx, int32_t *lacc, int32_t *racc) {
    saa_voice_t *v = &s->voice[idx];
    uint32_t grp = (idx >= 3u) ? 1u : 0u;
    uint32_t out; /* 0 = off, 1 = 50%, 2 = 100% */

    if (!v->noise) {
        out = (v->enable & ((v->pos >> (SAA_FRAC_BITS - 1u)) & 1u)) << 1;
    } else if (!v->enable) {
        out = (s->noise[grp].prng & 1u) << 1;
    } else {
        uint32_t tone = (v->pos >> (SAA_FRAC_BITS - 1u)) & 1u;
        out = tone ? (2u - (s->noise[grp].prng & 1u)) : 0u;
    }

    if ((idx != 2u && idx != 5u) || (s->env[grp].type & 0x80u) == 0u) {
        if (out == 0u) {
            return;
        }
        uint32_t shift = 2u - out;
        *lacc += (int32_t)v->lvolume >> shift;
        *racc += (int32_t)v->rvolume >> shift;
        return;
    }

    /* Active envelope inverts mixer gate: tone=0, noise=0 outputs envelope directly. */
    uint32_t env_out = 2u - out;
    if (env_out == 0u) {
        return;
    }

    saa_env_t *e = &s->env[grp];
    uint32_t mask = (e->type & 0x10u) ? 14u : 15u;
    uint32_t factor = (e->step < 32u) ? (k_saa_env[(e->type >> 1) & 7u][e->step] & mask) : 0u;

    /* Hardware drops channel amplitude to 3-bit resolution when envelope is active. */
    uint32_t shift = 2u - env_out;
    int32_t lv = ((int32_t)v->lvolume & ~0x100) >> shift;
    int32_t rv = ((int32_t)v->rvolume & ~0x100) >> shift;
    *lacc += (lv * (int32_t)factor) >> 4;
    if (e->type & 1u) {
        factor ^= mask;
    }
    *racc += (rv * (int32_t)factor) >> 4;
}

__attribute__((section(".ramfunc")))
static void saa_accum_sample(saa1099_t *s, int32_t *lacc, int32_t *racc) {
    if (!s->enable || s->sync) {
        return;
    }
    int32_t l = *lacc;
    int32_t r = *racc;

    s->voice[0].pos += s->voice[0].step;
    saa_add_voice(s, 0u, &l, &r);

    s->voice[1].pos += s->voice[1].step;
    saa_add_voice(s, 1u, &l, &r);
    saa_env_step_internal(&s->env[0], s->voice[1].step);

    s->voice[2].pos += s->voice[2].step;
    saa_add_voice(s, 2u, &l, &r);

    s->voice[3].pos += s->voice[3].step;
    saa_add_voice(s, 3u, &l, &r);

    s->voice[4].pos += s->voice[4].step;
    saa_add_voice(s, 4u, &l, &r);
    saa_env_step_internal(&s->env[1], s->voice[4].step);

    s->voice[5].pos += s->voice[5].step;
    saa_add_voice(s, 5u, &l, &r);

    *lacc = l;
    *racc = r;

    for (uint32_t g = 0u; g < 2u; ++g) {
        s->noise[g].pos += s->noise[g].step;
        while (s->noise[g].pos >= SAA_FRAC_ONE) {
            s->noise[g].pos -= SAA_FRAC_ONE;
            uint32_t p = s->noise[g].prng;
            s->noise[g].prng = (p << 1) | (((p >> 17) ^ (p >> 10)) & 1u);
        }
    }
}

void cms_synth_reset(cms_synth_t *c) {
    c->addr[0] = 0u;
    c->addr[1] = 0u;
    saa_reset(&c->chip[0]);
    saa_reset(&c->chip[1]);
}

void cms_synth_write(cms_synth_t *c, uint8_t chip_idx, uint8_t is_addr, uint8_t data) {
    uint8_t idx = chip_idx & 1u;
    if (is_addr) {
        uint8_t reg = data & 0x1Fu;
        c->addr[idx] = reg;
        if (reg == 0x18u || reg == 0x19u) {
            saa_env_t *e = &c->chip[idx].env[reg & 1u];
            if ((e->type & 0xA0u) == 0xA0u) {
                saa_env_tick(e);
            }
        }
    } else {
        saa_write_reg(&c->chip[idx], c->addr[idx], data);
    }
}

void cms_synth_sample(cms_synth_t *c, int16_t *out_l, int16_t *out_r) {
    int32_t l = 0;
    int32_t r = 0;
    saa_accum_sample(&c->chip[0], &l, &r);
    saa_accum_sample(&c->chip[1], &l, &r);

    /* Center unipolar [0..46080] sum around zero for signed 16-bit PCM. */
    *out_l = (int16_t)(l - 23040);
    *out_r = (int16_t)(r - 23040);
}

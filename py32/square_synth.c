/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Fixed-point Tandy SN76489 (NCR8496) and CMS 2x SAA1099 synthesizers.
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

#ifdef __riscv
/* Precomputed 256-entry Tandy divisor LUT (d=1..255, d=0 -> 0x400) avoids __udivsi3 on RV32EC. */
#define TND_D(n) (TANDY_STEP_NUM / ((n) ? (n) : 0x400u))
#define TND_D8(n) TND_D(n), TND_D((n)+1), TND_D((n)+2), TND_D((n)+3), \
                  TND_D((n)+4), TND_D((n)+5), TND_D((n)+6), TND_D((n)+7)
#define TND_D32(n) TND_D8(n), TND_D8((n)+8), TND_D8((n)+16), TND_D8((n)+24)
static const uint32_t k_tandy_step_lo[256] = {
    TND_D32(0),   TND_D32(32),  TND_D32(64),  TND_D32(96),
    TND_D32(128), TND_D32(160), TND_D32(192), TND_D32(224)
};
#undef TND_D32
#undef TND_D8
#undef TND_D
#endif

static uint32_t tandy_step_from_div(uint16_t divisor) {
#ifdef __riscv
    if (divisor < 256u) {
        return k_tandy_step_lo[divisor];
    }
#endif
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
    case 4u: {
        uint16_t nf = (data & 0x80u)
            ? (uint16_t)((v->rawfreq & 0x3F0u) | (data & 0x0Fu))
            : (uint16_t)((v->rawfreq & 0x00Fu) | ((uint16_t)(data & 0x3Fu) << 4));
        if (nf != v->rawfreq) {
            v->rawfreq = nf;
            v->step = tandy_step_from_div(nf);
            if (chan == 2u && (s->noise_control & 3u) == 3u) {
                s->voice[3].step = v->step;
            }
        }
        break;
    }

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

/* 32-bit phase accumulator: bit 31 is tone output, unsigned add wrap is one full cycle. */
#define SAA_PRNG_INIT   0xFFFFFu

/* ((14318181 / 4) << 24) / 48000 = 1251349317 (exact 32-bit numerator, shifted by octave). */
#define SAA_STEP_NUM    ((uint32_t)((((uint64_t)(14318181u / 4u)) << 24u) / PY32VOX_SYNTH_RATE_HZ))

const uint8_t k_saa_env[8][32] = {
    {  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15, 15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15 },
    { 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    {  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,  0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15 },
};

/*
 * 2-bit mixer outputs indexed by ((tone << 1) | noise) * 2: 0=off, 1=50%, 2=100%.
 * Entries 0..3: normal voice (mix 0..3). Entries 4..7: active envelope (2 - normal).
 */
static const uint8_t k_saa_mix_lut[8] = {
    0x00u, 0xA0u, 0x88u, 0x60u,
    0xAAu, 0x0Au, 0x22u, 0x4Au
};

#ifdef __riscv
/* Precomputed 256-entry SAA1099 base-step LUT eliminates __udivsi3 on CMS pitch writes. */
#define SAA_F(n) (SAA_STEP_NUM / (511u - (uint32_t)(n)))
#define SAA_F8(n) SAA_F(n), SAA_F((n)+1), SAA_F((n)+2), SAA_F((n)+3), \
                  SAA_F((n)+4), SAA_F((n)+5), SAA_F((n)+6), SAA_F((n)+7)
#define SAA_F32(n) SAA_F8(n), SAA_F8((n)+8), SAA_F8((n)+16), SAA_F8((n)+24)
static const uint32_t k_saa_step[256] = {
    SAA_F32(0),   SAA_F32(32),  SAA_F32(64),  SAA_F32(96),
    SAA_F32(128), SAA_F32(160), SAA_F32(192), SAA_F32(224)
};
#undef SAA_F32
#undef SAA_F8
#undef SAA_F
#endif

static uint32_t saa_voice_step(const saa_voice_t *v) {
#ifdef __riscv
    uint32_t base = k_saa_step[v->frequency];
#else
    uint32_t base = SAA_STEP_NUM / (511u - (uint32_t)v->frequency);
#endif
    return base << (uint32_t)(v->octave & 7u);
}

static uint32_t saa_noise_step(const saa1099_t *s, uint32_t gen) {
    uint8_t f = s->noise[gen].frequency;
    if (f != 3u) {
        return (SAA_STEP_NUM << 1) >> f;
    }
    return s->voice[gen * 3u].step << 1;
}

static inline void saa_update_voice_lut(saa1099_t *s, uint32_t ch) {
    uint32_t idx = s->voice[ch].mix;
    if ((ch == 2u && (s->env[0].type & 0x80u) != 0u) ||
        (ch == 5u && (s->env[1].type & 0x80u) != 0u)) {
        idx += 4u;
    }
    s->voice[ch].out_lut = k_saa_mix_lut[idx];
}

static inline uint32_t saa_pack_lr_half(uint8_t vol) {
    return (((uint32_t)(vol >> 4) << 7) << 16) | ((uint32_t)(vol & 0x0Fu) << 7);
}

static inline uint32_t saa_mul4(uint32_t a, uint32_t b) {
    uint32_t acc = 0u;
    if (b & 1u) { acc += a; }
    if (b & 2u) { acc += a << 1; }
    if (b & 4u) { acc += a << 2; }
    if (b & 8u) { acc += a << 3; }
    return acc;
}

static inline void saa_update_env_vol(saa1099_t *s, uint32_t grp) {
    saa_env_t *e = &s->env[grp];
    saa_voice_t *v = &s->voice[grp * 3u + 2u];
    uint8_t vol = e->vol_reg;
    if ((e->type & 0x80u) == 0u) {
        v->lr_half = saa_pack_lr_half(vol);
        return;
    }
    uint32_t mask = (e->type & 0x10u) ? 14u : 15u;
    uint32_t lf = (e->step < 32u) ? (k_saa_env[(e->type >> 1) & 7u][e->step] & mask) : 0u;
    uint32_t rf = (e->type & 1u) ? (lf ^ mask) : lf;
    /* Hardware drops channel amplitude to 3-bit resolution when envelope is active. */
#ifdef __arm__
    uint32_t lv_half = ((((uint32_t)vol & 0x0Eu) << 7) * lf) >> 4;
    uint32_t rv_half = ((((uint32_t)(vol >> 4) & 0x0Eu) << 7) * rf) >> 4;
#else
    uint32_t lv_half = saa_mul4(((uint32_t)vol & 0x0Eu) << 7, lf) >> 4;
    uint32_t rv_half = saa_mul4(((uint32_t)(vol >> 4) & 0x0Eu) << 7, rf) >> 4;
#endif
    v->lr_half = (rv_half << 16) | lv_half;
}

static void saa_update_voice_step(saa1099_t *s, uint32_t ch) {
    s->voice[ch].step = saa_voice_step(&s->voice[ch]);
    if (ch == 0u && s->noise[0].frequency == 3u) {
        s->noise[0].step = saa_noise_step(s, 0u);
    } else if (ch == 3u && s->noise[1].frequency == 3u) {
        s->noise[1].step = saa_noise_step(s, 1u);
    }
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

static inline void saa_env_tick(saa1099_t *s, uint32_t grp) {
    saa_env_t *e = &s->env[grp];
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
    saa_update_env_vol(s, grp);
}

static void saa_write_reg(saa1099_t *s, uint8_t reg, uint8_t data) {
    switch (reg) {
    case 0x00u: case 0x01u: case 0x02u: case 0x03u: case 0x04u: case 0x05u: {
        uint8_t ch = reg & 7u;
        if (ch == 2u) {
            s->env[0].vol_reg = data;
            saa_update_env_vol(s, 0u);
        } else if (ch == 5u) {
            s->env[1].vol_reg = data;
            saa_update_env_vol(s, 1u);
        } else {
            s->voice[ch].lr_half = saa_pack_lr_half(data);
        }
        break;
    }
    case 0x08u: case 0x09u: case 0x0Au: case 0x0Bu: case 0x0Cu: case 0x0Du: {
        uint8_t ch = reg & 7u;
        if (s->voice[ch].frequency != data) {
            s->voice[ch].frequency = data;
            saa_update_voice_step(s, ch);
        }
        break;
    }
    case 0x10u: case 0x11u: case 0x12u: {
        uint8_t ch = (uint8_t)(2u * (reg & 3u));
        s->voice[ch].octave = data & 0x0Fu;
        saa_update_voice_step(s, ch);
        ch++;
        s->voice[ch].octave = (data >> 4) & 0x0Fu;
        saa_update_voice_step(s, ch);
        break;
    }
    case 0x14u:
    case 0x15u: {
        uint8_t bit = (uint8_t)(1u << (reg - 0x14u));
        for (uint32_t i = 0u; i < 6u; ++i) {
            if ((data >> i) & 1u) {
                s->voice[i].mix |= bit;
            } else {
                s->voice[i].mix &= (uint8_t)~bit;
            }
            saa_update_voice_lut(s, i);
        }
        break;
    }
    case 0x16u:
        s->noise[0].frequency = data & 3u;
        s->noise[0].step = saa_noise_step(s, 0u);
        s->noise[1].frequency = (data >> 4) & 3u;
        s->noise[1].step = saa_noise_step(s, 1u);
        break;
    case 0x18u:
    case 0x19u: {
        uint8_t grp = reg & 1u;
        s->env[grp].type = data;
        s->env[grp].step = 0u;
        s->env[grp].frac = 0u;
        saa_update_voice_lut(s, grp * 3u + 2u);
        saa_update_env_vol(s, grp);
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
            uint32_t grp = reg & 1u;
            if ((c->chip[idx].env[grp].type & 0xA0u) == 0xA0u) {
                saa_env_tick(&c->chip[idx], grp);
            }
        }
    } else {
        saa_write_reg(&c->chip[idx], c->addr[idx], data);
    }
}

#if defined(__arm__) && !defined(CMS_REFERENCE)
_Static_assert(offsetof(cms_synth_t, chip) == 4 && sizeof(saa1099_t) == 148 &&
               offsetof(saa1099_t, enable) == 0 && offsetof(saa1099_t, sync) == 1 &&
               offsetof(saa1099_t, voice) == 4 && offsetof(saa1099_t, noise) == 100 &&
               offsetof(saa1099_t, env) == 132, "CMS chip layout");
_Static_assert(sizeof(saa_voice_t) == 16 && offsetof(saa_voice_t, lr_half) == 0 &&
               offsetof(saa_voice_t, step) == 4 && offsetof(saa_voice_t, pos) == 8 &&
               offsetof(saa_voice_t, out_lut) == 15, "CMS voice layout");
_Static_assert(sizeof(saa_noise_t) == 16 && offsetof(saa_noise_t, step) == 4 &&
               offsetof(saa_noise_t, pos) == 8 && offsetof(saa_noise_t, prng) == 12 &&
               sizeof(saa_env_t) == 8 && offsetof(saa_env_t, frac) == 0 &&
               offsetof(saa_env_t, type) == 4 && offsetof(saa_env_t, step) == 5 &&
               offsetof(saa_env_t, vol_reg) == 6, "CMS noise and envelope layout");
#else
static inline uint32_t saa_step_voice(saa_voice_t *v, uint32_t nbit_sh) {
    uint32_t pos = v->pos + v->step;
    v->pos = pos;
    uint32_t sh = ((pos >> 31) << 2) | nbit_sh;
    uint32_t out = ((uint32_t)v->out_lut >> sh) & 3u;
    /* out is 0, 1, or 2: avoid __mulsi3 on RV32EC. */
    return (out == 2u) ? (v->lr_half << 1) : (out ? v->lr_half : 0u);
}

#if defined(__arm__) || defined(__riscv)
__attribute__((section(".ramfunc.cms_synth_sample")))
#endif
void cms_synth_sample(cms_synth_t *c, int16_t *out_l, int16_t *out_r) {
    /* Packed [R:16 | L:16] accumulator: 12 voices max 46080 <= 65535, zero cross-lane carry. */
    uint32_t lr = 0u;

    for (uint32_t ci = 0u; ci < 2u; ++ci) {
        saa1099_t *s = &c->chip[ci];
        if (!s->enable || s->sync) {
            continue;
        }
        for (uint32_t g = 0u; g < 2u; ++g) {
            saa_voice_t *v = &s->voice[g * 3u];
            uint32_t nbit_sh = (s->noise[g].prng & 1u) << 1;

            lr += saa_step_voice(&v[0], nbit_sh);
            lr += saa_step_voice(&v[1], nbit_sh);

            saa_env_t *e = &s->env[g];
            if ((e->type & 0xA0u) == 0x80u) {
                uint32_t prev = e->frac;
                uint32_t next = prev + (v[1].step << 1);
                e->frac = next;
                if (next < prev) {
                    saa_env_tick(s, g);
                }
            }

            lr += saa_step_voice(&v[2], nbit_sh);

            /* Max SAA1099 noise rate is 27.965 kHz < 48 kHz, so at most one tick per sample. */
            uint32_t nprev = s->noise[g].pos;
            uint32_t nnext = nprev + s->noise[g].step;
            s->noise[g].pos = nnext;
            if (nnext < nprev) {
                uint32_t p = s->noise[g].prng;
                s->noise[g].prng = (p << 1) | (((p >> 17) ^ (p >> 10)) & 1u);
            }
        }
    }

    /* Center unipolar [0..46080] sum around zero for signed 16-bit PCM. */
    *out_l = (int16_t)((int32_t)(lr & 0xFFFFu) - 23040);
    *out_r = (int16_t)((int32_t)(lr >> 16) - 23040);
}
#endif

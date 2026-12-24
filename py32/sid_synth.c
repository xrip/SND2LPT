/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Innovation SSI-2001 (MOS 6581 SID) synthesizer at 32 kHz for PY32F003. */

#include <stddef.h>
#include "sid_synth.h"
#include "sid_tables.h"

extern void *memset(void *dst, int c, size_t n);

#define SID_CYCLES_Q16 ((uint32_t)((((uint64_t)SID_CLOCK_HZ << 16) + (SID_SAMPLE_RATE / 2u)) / SID_SAMPLE_RATE))

enum {
    SID_ENV_ATTACK  = 0u,
    SID_ENV_DECAY   = 1u,
    SID_ENV_RELEASE = 2u
};

/* Exact MOS 6581 ADSR 15-bit LFSR rate periods in SID clock cycles. */
static const uint16_t k_sid_rate[16] = {
       9u,    32u,    63u,    95u,   149u,   220u,   267u,   313u,
     392u,   977u,  1954u,  3126u,  3907u, 11720u, 19532u, 31251u
};

/* Resonance 0..15 -> SVF damping in Q12 (4096 = gentle, 580 = high resonance). */
static const uint16_t k_sid_damp_q12[16] = {
    4096u, 3720u, 3380u, 3060u, 2760u, 2480u, 2220u, 1980u,
    1760u, 1550u, 1360u, 1180u, 1020u,  860u,  720u,  580u
};

#ifdef __arm__
/* Thumb-1 .ramfunc 2x-oversampled nonlinear MOS 6581 SVF step. */
extern int32_t sid_filter_2x_m0(sid_filter_t *flt, int32_t in, uint32_t mode);
#else
static int32_t sid_filter_2x_m0(sid_filter_t *flt, int32_t in, uint32_t mode) {
    int32_t lp = flt->lp;
    int32_t bp = flt->bp;
    int32_t f  = (int32_t)flt->f_q14;
    int32_t d  = (int32_t)flt->damp_q12;
    int32_t hp = 0;

    for (uint32_t pass = 0u; pass < 2u; ++pass) {
        hp = in - lp - ((bp * d) >> 12);
        bp += (hp * f) >> 14;
        if (bp > 12288) {
            bp = 12288 + ((bp - 12288) >> 2);
        } else if (bp < -12288) {
            bp = -12288 + ((bp + 12288) >> 2);
        }
        lp += (bp * f) >> 14;
    }

    flt->lp = lp;
    flt->bp = bp;

    int32_t out = 0;
    if (mode & 0x10u) { out += lp; }
    if (mode & 0x20u) { out += bp; }
    if (mode & 0x40u) { out += hp; }
    return out;
}
#endif

static inline int16_t sid_sat_s16(int32_t x) {
    if (x > 32767) { return 32767; }
    if (x < -32768) { return -32768; }
    return (int16_t)x;
}

static void sid_update_filter(sid_synth_t *s) {
    uint32_t fc = ((uint32_t)s->regs[0x16] << 3) | ((uint32_t)s->regs[0x15] & 7u);
    uint32_t idx = fc >> 3;
    uint32_t frac = fc & 7u;
    uint32_t a = k_sid_fc_q14[idx];
    uint32_t b = (idx < 255u) ? k_sid_fc_q14[idx + 1u] : a;
    s->flt.f_q14 = (uint16_t)(a + (((b - a) * frac) >> 3));
    s->flt.damp_q12 = k_sid_damp_q12[s->regs[0x17] >> 4];
    s->flt_route = s->regs[0x17] & 0x07u;
}

static inline uint32_t sid_noise_out12(uint32_t r) {
    return (((r & (1u << 20)) >> 9) |
            ((r & (1u << 18)) >> 8) |
            ((r & (1u << 14)) >> 5) |
            ((r & (1u << 11)) >> 3) |
            ((r & (1u <<  9)) >> 2) |
            ((r & (1u <<  5)) << 1) |
            ((r & (1u <<  2)) << 3) |
            ((r & (1u <<  0)) << 4));
}

void sid_synth_reset(sid_synth_t *s) {
    memset(s, 0, sizeof(*s));
    for (uint32_t i = 0u; i < 3u; ++i) {
        s->voice[i].lfsr = 0x7FFFF8u;
        s->voice[i].noise_out12 = (uint16_t)sid_noise_out12(0x7FFFF8u);
        s->voice[i].env_state = SID_ENV_RELEASE;
    }
    sid_update_filter(s);
}

void sid_synth_write(sid_synth_t *s, uint8_t reg, uint8_t val) {
    reg &= 0x1Fu;
    s->regs[reg] = val;

    if (reg < 21u) {
        uint32_t vi = reg / 7u;
        uint32_t vr = reg - (vi * 7u);
        sid_voice_t *v = &s->voice[vi];
        uint32_t base = vi * 7u;

        switch (vr) {
        case 0u:
        case 1u: {
            uint32_t freq = (uint32_t)s->regs[base] | ((uint32_t)s->regs[base + 1u] << 8);
            v->phase_inc = (uint32_t)(((uint64_t)freq * (uint64_t)SID_CYCLES_Q16) >> 8);
            break;
        }
        case 2u:
        case 3u:
            v->pw = (uint16_t)((uint32_t)s->regs[base + 2u] | (((uint32_t)s->regs[base + 3u] & 0x0Fu) << 8));
            break;
        case 4u: {
            uint8_t old_ctrl = v->ctrl;
            v->ctrl = val;
            if ((val & 0x08u) != 0u) {
                v->phase = 0u;
                v->lfsr = 0x7FFFF8u;
                v->noise_out12 = (uint16_t)sid_noise_out12(0x7FFFF8u);
            }
            if ((old_ctrl & 1u) == 0u && (val & 1u) != 0u) {
                v->env_state = SID_ENV_ATTACK;
            } else if ((old_ctrl & 1u) != 0u && (val & 1u) == 0u) {
                v->env_state = SID_ENV_RELEASE;
            }
            break;
        }
        case 5u:
            v->atk_rate = (uint8_t)(val >> 4);
            v->dec_rate = val & 0x0Fu;
            break;
        case 6u:
            v->sus_level = (uint8_t)((val & 0xF0u) | (val >> 4));
            v->rel_rate = val & 0x0Fu;
            break;
        default:
            break;
        }
        return;
    }

    if (reg <= 0x17u) {
        sid_update_filter(s);
    } else if (reg == 0x18u) {
        s->master_vol = val & 0x0Fu;
        s->flt_mode = val & 0xF0u;
    }
}

static inline uint32_t sid_exp_period(uint32_t env) {
    if (env > 0x5Du) { return 1u; }
    if (env > 0x36u) { return 2u; }
    if (env > 0x1Au) { return 4u; }
    if (env > 0x0Eu) { return 8u; }
    if (env > 0x06u) { return 16u; }
    return (env == 0u) ? 1u : 30u;
}

#ifdef __arm__
#define SID_RAMFUNC __attribute__((section(".ramfunc"), optimize("Os"), noinline))
#else
#define SID_RAMFUNC
#endif

SID_RAMFUNC
static void sid_step_env(sid_voice_t *v, uint32_t ticks) {
    uint32_t st = v->env_state;
    uint32_t env = v->env;
    if (st == SID_ENV_RELEASE && env == 0u) {
        return;
    }
    if (st == SID_ENV_DECAY && env == v->sus_level) {
        return;
    }

    uint32_t per = (st == SID_ENV_ATTACK)
        ? k_sid_rate[v->atk_rate]
        : ((st == SID_ENV_DECAY) ? k_sid_rate[v->dec_rate] : k_sid_rate[v->rel_rate]);

    uint32_t cnt = (uint32_t)v->rate_cnt + ticks;
    if (cnt < per) {
        v->rate_cnt = (uint16_t)cnt;
        return;
    }

    do {
        cnt -= per;
        if (st == SID_ENV_ATTACK) {
            if (++env >= 255u) {
                env = 255u;
                st = SID_ENV_DECAY;
                per = k_sid_rate[v->dec_rate];
                v->exp_cnt = 0u;
            }
        } else {
            uint32_t eper = sid_exp_period(env);
            if (++v->exp_cnt >= eper) {
                v->exp_cnt = 0u;
                if (st == SID_ENV_DECAY) {
                    if (env != v->sus_level && env > 0u) {
                        env--;
                    }
                } else if (env > 0u) {
                    env--;
                }
            }
        }
    } while (cnt >= per);

    v->rate_cnt = (uint16_t)cnt;
    v->env = (uint8_t)env;
    v->env_state = (uint8_t)st;
}

static inline uint32_t sid_tri_xor(uint32_t ctrl, uint32_t p, uint32_t mod_phase) {
    uint32_t msb_src = (ctrl & 0x04u) ? (p ^ mod_phase) : p;
    return p ^ (uint32_t)((int32_t)msb_src >> 31);
}

SID_RAMFUNC
static int32_t sid_voice_wave12(sid_voice_t *v, uint32_t mod_phase) {
    uint32_t wf = (uint32_t)v->ctrl >> 4;
    if (wf == 0u) {
        return (int32_t)v->last_out12;
    }

    uint32_t p = v->phase;
    uint32_t out12;

    if (wf == 1u) {
        /* Branch-free 12-bit triangle with ring modulation via sign-bit XOR. */
        out12 = (sid_tri_xor(v->ctrl, p, mod_phase) >> 19) & 0xFFEu;
    } else if (wf == 2u) {
        out12 = p >> 20;
    } else if (wf == 4u) {
        out12 = ((p >> 20) >= v->pw) ? 0xFFFu : 0u;
    } else if (wf == 8u) {
        out12 = v->noise_out12;
    } else if (wf == 3u) {
        out12 = (uint32_t)k_sid_comb[0][p >> 24] << 4;
    } else if (wf == 5u) {
        uint32_t tri_idx = (sid_tri_xor(v->ctrl, p, mod_phase) >> 23) & 0xFFu;
        out12 = ((p >> 20) >= v->pw) ? ((uint32_t)k_sid_comb[1][tri_idx] << 4) : 0u;
    } else if (wf < 8u) {
        out12 = ((p >> 20) >= v->pw) ? ((uint32_t)k_sid_comb[wf - 4u][p >> 24] << 4) : 0u;
    } else {
        out12 = 0u;
    }

    v->last_out12 = (uint16_t)out12;
    return (int32_t)out12;
}

SID_RAMFUNC
int16_t sid_synth_sample(sid_synth_t *s) {
    s->tick_frac += SID_CYCLES_Q16;
    uint32_t ticks = s->tick_frac >> 16;
    s->tick_frac &= 0xFFFFu;

    uint32_t prev[3];
    for (uint32_t i = 0u; i < 3u; ++i) {
        sid_voice_t *v = &s->voice[i];
        prev[i] = v->phase;
        if ((v->ctrl & 0x08u) == 0u) {
            uint32_t inc = v->phase_inc;
            if ((v->ctrl & 0x80u) != 0u) {
                /* Count rising edges of bit 19 (bit 27 left-aligned) for 23-bit LFSR. */
                uint32_t off = (prev[i] + 0x08000000u) & 0x0FFFFFFFu;
                uint32_t edges = (off + inc) >> 28;
                if (edges != 0u) {
                    uint32_t r = v->lfsr;
                    do {
                        uint32_t b0 = ((r >> 22) ^ (r >> 17)) & 1u;
                        r = ((r << 1) | b0) & 0x7FFFFFu;
                    } while (--edges != 0u);
                    v->lfsr = r;
                    v->noise_out12 = (uint16_t)sid_noise_out12(r);
                }
            }
            v->phase = prev[i] + inc;
        }
    }

    int32_t filt_in = 0;
    int32_t unfilt = 0;
    uint32_t route = s->flt_route;

    for (uint32_t i = 0u; i < 3u; ++i) {
        sid_voice_t *v = &s->voice[i];
        uint32_t mod = (i == 0u) ? 2u : (i - 1u);
        if ((v->ctrl & 0x02u) != 0u && (v->ctrl & 0x08u) == 0u) {
            if ((int32_t)(~prev[mod] & s->voice[mod].phase) < 0) {
                v->phase = 0u;
            }
        }
        sid_step_env(v, ticks);
        if (v->env != 0u) {
            int32_t w = sid_voice_wave12(v, s->voice[mod].phase);
            int32_t out = ((w - 2048) * (int32_t)v->env) >> 8;
            if ((route & (1u << i)) != 0u) {
                filt_in += out;
            } else if (i != 2u || (s->flt_mode & 0x80u) == 0u) {
                unfilt += out;
            }
        }
    }

    int32_t mixed = unfilt;
    if ((s->flt_mode & 0x70u) != 0u) {
        mixed += sid_filter_2x_m0(&s->flt, filt_in, s->flt_mode);
    }

    /* Add 6581 master-volume DC bias so $D418 4-bit digi speech works, then DC-block. */
    int32_t raw = ((mixed + 320) * (int32_t)s->master_vol) >> 2;
    s->dc_state += ((raw * 1024) - s->dc_state) >> 10;
    return sid_sat_s16(raw - (s->dc_state >> 10));
}

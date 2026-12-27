/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Block-rendered integer YM3812 (OPL2) synthesizer at 32 kHz for 48 MHz Cortex-M0+.
 * Renders 16 samples per block. The active_mask bitfield skips silent channels in 0 cycles.
 */

#include <stddef.h>
#include "opl2_fast.h"
#include "py32_config.h"
#ifdef OPL2_COMPACT_TABLES
#include "wf_rom_compact.h"
#else
#include "wf_rom.h"
#endif

typedef struct {
    opl2f_op_t *mod;
    opl2f_op_t *car;
    uint32_t env_pack;
    uint32_t inc_m;
    uint32_t inc_c;
    uint32_t fb_sh;
} opl2_fm_args_t;

#ifdef __arm__
_Static_assert(offsetof(opl2f_op_t, wf_ptr) == 0u,  "opl2f_op_t.wf_ptr offset");
_Static_assert(offsetof(opl2f_op_t, phase)  == 4u,  "opl2f_op_t.phase offset");
_Static_assert(offsetof(opl2f_op_t, out)    == 34u, "opl2f_op_t.out offset");
_Static_assert(offsetof(opl2f_op_t, prout)  == 36u, "opl2f_op_t.prout offset");
_Static_assert(offsetof(opl2_fm_args_t, mod)      == 0u,  "args.mod offset");
_Static_assert(offsetof(opl2_fm_args_t, car)      == 4u,  "args.car offset");
_Static_assert(offsetof(opl2_fm_args_t, env_pack) == 8u,  "args.env_pack offset");
_Static_assert(offsetof(opl2_fm_args_t, inc_m)    == 12u, "args.inc_m offset");
_Static_assert(offsetof(opl2_fm_args_t, inc_c)    == 16u, "args.inc_c offset");
_Static_assert(offsetof(opl2_fm_args_t, fb_sh)    == 20u, "args.fb_sh offset");
#endif

typedef struct {
    opl2f_op_t *op;
    uint32_t env_sh3;
    uint32_t inc;
    uint32_t fb_sh;
} opl2_add_args_t;

#ifdef __arm__
_Static_assert(offsetof(opl2_add_args_t, op)      == 0u,  "add_args.op offset");
_Static_assert(offsetof(opl2_add_args_t, env_sh3) == 4u,  "add_args.env_sh3 offset");
_Static_assert(offsetof(opl2_add_args_t, inc)     == 8u,  "add_args.inc offset");
_Static_assert(offsetof(opl2_add_args_t, fb_sh)   == 12u, "add_args.fb_sh offset");
#endif

#if defined(__riscv) && defined(OPL2_COMPACT_TABLES)
_Static_assert(offsetof(opl2f_op_t, phase) == 0u,  "opl2f_op_t.phase offset");
_Static_assert(offsetof(opl2f_op_t, out)   == 26u, "opl2f_op_t.out offset");
_Static_assert(offsetof(opl2f_op_t, prout) == 28u, "opl2f_op_t.prout offset");
_Static_assert(offsetof(opl2f_op_t, wf)    == 42u, "opl2f_op_t.wf offset");
_Static_assert(offsetof(opl2_fm_args_t, mod)      == 0u,  "args.mod offset");
_Static_assert(offsetof(opl2_fm_args_t, car)      == 4u,  "args.car offset");
_Static_assert(offsetof(opl2_fm_args_t, env_pack) == 8u,  "args.env_pack offset");
_Static_assert(offsetof(opl2_fm_args_t, inc_m)    == 12u, "args.inc_m offset");
_Static_assert(offsetof(opl2_fm_args_t, inc_c)    == 16u, "args.inc_c offset");
_Static_assert(offsetof(opl2_fm_args_t, fb_sh)    == 20u, "args.fb_sh offset");
extern void opl2_fm_ch16_rv32(const opl2_fm_args_t *args, int32_t *mix,
                              const uint16_t *logsin_q, const int16_t *exprom_inv);
#endif

#ifdef __arm__
extern void opl2_fm_ch16_m0(const opl2_fm_args_t *args, int32_t *mix, const int16_t *exprom_inv);
extern void opl2_op_add16_m0(const opl2_add_args_t *args, int32_t *mix, const int16_t *exprom_inv);
#endif

extern void *memset(void *dst, int c, size_t n);

#define EG_FRAC_BITS  11u
#define EG_MAX_VAL    (511u << EG_FRAC_BITS)
#define EG_SILENT_VAL (496u << EG_FRAC_BITS)

/* 512 B bitwise-inverted exp table (~exprom). Keep in Flash when compact to save SRAM. */
#define INV(x) ((int16_t)~(uint16_t)(x))
#ifndef OPL2_COMPACT_TABLES
__attribute__((section(".data.opl2_exprom")))
#endif
static const int16_t k_exprom_inv[256] = {
    INV(0xff4), INV(0xfea), INV(0xfde), INV(0xfd4), INV(0xfc8), INV(0xfbe), INV(0xfb4), INV(0xfa8),
    INV(0xf9e), INV(0xf92), INV(0xf88), INV(0xf7e), INV(0xf72), INV(0xf68), INV(0xf5c), INV(0xf52),
    INV(0xf48), INV(0xf3e), INV(0xf32), INV(0xf28), INV(0xf1e), INV(0xf14), INV(0xf08), INV(0xefe),
    INV(0xef4), INV(0xeea), INV(0xee0), INV(0xed4), INV(0xeca), INV(0xec0), INV(0xeb6), INV(0xeac),
    INV(0xea2), INV(0xe98), INV(0xe8e), INV(0xe84), INV(0xe7a), INV(0xe70), INV(0xe66), INV(0xe5c),
    INV(0xe52), INV(0xe48), INV(0xe3e), INV(0xe34), INV(0xe2a), INV(0xe20), INV(0xe16), INV(0xe0c),
    INV(0xe04), INV(0xdfa), INV(0xdf0), INV(0xde6), INV(0xddc), INV(0xdd2), INV(0xdca), INV(0xdc0),
    INV(0xdb6), INV(0xdac), INV(0xda4), INV(0xd9a), INV(0xd90), INV(0xd88), INV(0xd7e), INV(0xd74),
    INV(0xd6a), INV(0xd62), INV(0xd58), INV(0xd50), INV(0xd46), INV(0xd3c), INV(0xd34), INV(0xd2a),
    INV(0xd22), INV(0xd18), INV(0xd10), INV(0xd06), INV(0xcfe), INV(0xcf4), INV(0xcec), INV(0xce2),
    INV(0xcda), INV(0xcd0), INV(0xcc8), INV(0xcbe), INV(0xcb6), INV(0xcae), INV(0xca4), INV(0xc9c),
    INV(0xc92), INV(0xc8a), INV(0xc82), INV(0xc78), INV(0xc70), INV(0xc68), INV(0xc60), INV(0xc56),
    INV(0xc4e), INV(0xc46), INV(0xc3c), INV(0xc34), INV(0xc2c), INV(0xc24), INV(0xc1c), INV(0xc12),
    INV(0xc0a), INV(0xc02), INV(0xbfa), INV(0xbf2), INV(0xbea), INV(0xbe0), INV(0xbd8), INV(0xbd0),
    INV(0xbc8), INV(0xbc0), INV(0xbb8), INV(0xbb0), INV(0xba8), INV(0xba0), INV(0xb98), INV(0xb90),
    INV(0xb88), INV(0xb80), INV(0xb78), INV(0xb70), INV(0xb68), INV(0xb60), INV(0xb58), INV(0xb50),
    INV(0xb48), INV(0xb40), INV(0xb38), INV(0xb32), INV(0xb2a), INV(0xb22), INV(0xb1a), INV(0xb12),
    INV(0xb0a), INV(0xb02), INV(0xafc), INV(0xaf4), INV(0xaec), INV(0xae4), INV(0xade), INV(0xad6),
    INV(0xace), INV(0xac6), INV(0xac0), INV(0xab8), INV(0xab0), INV(0xaa8), INV(0xaa2), INV(0xa9a),
    INV(0xa92), INV(0xa8c), INV(0xa84), INV(0xa7c), INV(0xa76), INV(0xa6e), INV(0xa68), INV(0xa60),
    INV(0xa58), INV(0xa52), INV(0xa4a), INV(0xa44), INV(0xa3c), INV(0xa36), INV(0xa2e), INV(0xa28),
    INV(0xa20), INV(0xa18), INV(0xa12), INV(0xa0c), INV(0xa04), INV(0x9fe), INV(0x9f6), INV(0x9f0),
    INV(0x9e8), INV(0x9e2), INV(0x9da), INV(0x9d4), INV(0x9ce), INV(0x9c6), INV(0x9c0), INV(0x9b8),
    INV(0x9b2), INV(0x9ac), INV(0x9a4), INV(0x99e), INV(0x998), INV(0x990), INV(0x98a), INV(0x984),
    INV(0x97c), INV(0x976), INV(0x970), INV(0x96a), INV(0x962), INV(0x95c), INV(0x956), INV(0x950),
    INV(0x948), INV(0x942), INV(0x93c), INV(0x936), INV(0x930), INV(0x928), INV(0x922), INV(0x91c),
    INV(0x916), INV(0x910), INV(0x90a), INV(0x904), INV(0x8fc), INV(0x8f6), INV(0x8f0), INV(0x8ea),
    INV(0x8e4), INV(0x8de), INV(0x8d8), INV(0x8d2), INV(0x8cc), INV(0x8c6), INV(0x8c0), INV(0x8ba),
    INV(0x8b4), INV(0x8ae), INV(0x8a8), INV(0x8a2), INV(0x89c), INV(0x896), INV(0x890), INV(0x88a),
    INV(0x884), INV(0x87e), INV(0x878), INV(0x872), INV(0x86c), INV(0x866), INV(0x860), INV(0x85a),
    INV(0x854), INV(0x850), INV(0x84a), INV(0x844), INV(0x83e), INV(0x838), INV(0x832), INV(0x82c),
    INV(0x828), INV(0x822), INV(0x81c), INV(0x816), INV(0x810), INV(0x80c), INV(0x806), INV(0x800)
};
#undef INV

static const uint8_t k_mult[16] = {
    1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30
};

static const uint8_t k_kslrom[16] = {
    0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64
};

static const uint8_t k_kslshift[4] = { 8, 1, 2, 0 };

/* Register offset (0..0x1F) -> packed (ch << 1) | op_in_ch, or -1 for gaps. */
static const int8_t k_ad_ch_op[0x20] = {
     0,  2,  4,  1,  3,  5, -1, -1,  6,  8, 10,  7,  9, 11, -1, -1,
    12, 14, 16, 13, 15, 17, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

#ifdef OPL2_SAMPLE_RATE_24K
#define OPL2_BLOCKS_PER_SEC 1500u
#define OPL2_RHY_LFSR_STEPS 4u
/* Scale native 49,716 Hz rate/phase step to 24,000 Hz (x2.07129, -0.18 cents). */
static inline uint32_t scale_49k_to_out(uint32_t x) {
    return (x << 1) + (x >> 4) + (x >> 7) + (x >> 10);
}
#else
#define OPL2_BLOCKS_PER_SEC 2000u
#define OPL2_RHY_LFSR_STEPS 3u
/* Scale native 49,716 Hz rate/phase step to 32,000 Hz (x1.55469, +1.1 cents). */
static inline uint32_t scale_49k_to_out(uint32_t x) {
    /* Multiply by 14 via shifts to avoid __mulsi3 on RV32EC. */
    uint32_t x14 = (x << 4) - (x << 1);
    return x + (x >> 1) + (x14 >> 8);
}
#endif

#if defined(OPL2_REFERENCE) || defined(OPL2_COMPACT_TABLES)
static uint32_t calc_block_rate(uint8_t raw_rate, uint8_t ksv, uint8_t ksr) {
    if (raw_rate == 0u) {
        return 0u;
    }
    uint32_t ks = ksr ? (uint32_t)ksv : (uint32_t)(ksv >> 2);
    uint32_t r = ((uint32_t)raw_rate << 2) + ks;
    if (r > 63u) {
        r = 63u;
    }
    uint32_t hi = r >> 2;
    uint32_t lo = r & 3u;
    return scale_49k_to_out((4u + lo) << hi);
}

#else
/* Key scaling can push a 4-bit rate up to index 75. The chip clamps at 63. */
#define RATE(x) ((x) + ((x) >> 1) + (((x) * 14u) >> 8))
#define ROW(n) RATE(4u << (n)), RATE(5u << (n)), RATE(6u << (n)), RATE(7u << (n))
#define MAX_ROW RATE(7u << 15), RATE(7u << 15), RATE(7u << 15), RATE(7u << 15)
static const uint32_t k_block_rate[] = {
    ROW(0), ROW(1), ROW(2), ROW(3), ROW(4), ROW(5), ROW(6), ROW(7),
    ROW(8), ROW(9), ROW(10), ROW(11), ROW(12), ROW(13), ROW(14), ROW(15),
    MAX_ROW, MAX_ROW, MAX_ROW
};
#undef MAX_ROW
#undef ROW
#undef RATE
#endif

static void op_update_ksl(opl2f_op_t *op, const opl2f_ch_t *ch) {
    int32_t ksl = ((int32_t)k_kslrom[ch->fnum >> 6] << 2) - ((8 - (int32_t)ch->block) << 5);
    if (ksl < 0) {
        ksl = 0;
    }
    op->tl_ksl = (uint16_t)(((uint32_t)op->tl << 2) + ((uint32_t)ksl >> k_kslshift[op->ksl]));
}

static void op_update_rates(opl2f_op_t *op, const opl2f_ch_t *ch) {
#if defined(OPL2_REFERENCE) || defined(OPL2_COMPACT_TABLES)
    op->atk_step = calc_block_rate(op->ar, ch->ksv, op->ksr);
    op->dec_step = calc_block_rate(op->dr, ch->ksv, op->ksr);
    op->rel_step = calc_block_rate(op->rr, ch->ksv, op->ksr);
#else
    const uint32_t *rates = k_block_rate + (op->ksr ? ch->ksv : ch->ksv >> 2);
    op->atk_step = op->ar ? rates[op->ar * 4u] : 0;
    op->dec_step = op->dr ? rates[op->dr * 4u] : 0;
    op->rel_step = op->rr ? rates[op->rr * 4u] : 0;
#endif
}

#ifdef OPL2_COMPACT_TABLES
static uint32_t mul_shift_add(uint32_t a, uint32_t b) {
    uint32_t acc = 0u;
    while (b != 0u) {
        if (b & 1u) { acc += a; }
        a <<= 1;
        b >>= 1;
    }
    return acc;
}
#endif

static inline int32_t opl2_vib_delta(int32_t vbase, uint8_t mult) {
#ifdef OPL2_COMPACT_TABLES
    uint32_t mag = (vbase < 0) ? (uint32_t)(-vbase) : (uint32_t)vbase;
    int32_t dv = (int32_t)(mul_shift_add(mag, k_mult[mult]) >> 1);
    if (vbase < 0) { dv = -dv; }
#else
    int32_t dv = (vbase * (int32_t)k_mult[mult]) >> 1;
#endif
#ifdef OPL2_SAMPLE_RATE_24K
    return dv << 1;
#else
    return dv + (dv >> 1);
#endif
}

static void op_update_inc(opl2f_op_t *op, const opl2f_ch_t *ch) {
    uint32_t base = (((uint32_t)ch->fnum << ch->block) >> 1);
#ifdef OPL2_COMPACT_TABLES
    uint32_t inc = mul_shift_add(base, k_mult[op->mult]) >> 1;
#else
    uint32_t inc = (base * k_mult[op->mult]) >> 1;
#endif
    op->phase_inc = scale_49k_to_out(inc);
}

static void op_key_on(opl2_fast_t *chip, uint32_t ch_idx, opl2f_op_t *op, uint8_t mask) {
    if (op->key == 0u) {
        op->phase = 0u;
        if (op->ar >= 15u) {
            op->eg_val = 0u;
            op->eg_state = OPL2F_EG_DECAY;
        } else {
            op->eg_state = OPL2F_EG_ATTACK;
        }
        chip->active_mask |= (uint16_t)(1u << ch_idx);
    }
    op->key |= mask;
}

static void op_key_off(opl2f_op_t *op, uint8_t mask) {
    op->key &= (uint8_t)~mask;
    if (op->key == 0u && op->eg_state != OPL2F_EG_OFF) {
        op->eg_state = OPL2F_EG_RELEASE;
    }
}

static void ch_set_pitch(opl2f_ch_t *ch, uint16_t fnum, uint8_t block, uint8_t nts) {
    uint8_t ksv = (uint8_t)((block << 1) | ((fnum >> (9u - nts)) & 1u));
#ifdef OPL2_REFERENCE
    const uint32_t rates_changed = 1, pitch_changed = 1, level_changed = 1;
#else
    /* NTS can change the key scale even when both pitch bytes repeat. */
    if (ch->ksv == ksv && ch->fnum == fnum) {
        return;
    }
    uint32_t rates_changed = ch->ksv != ksv;
    uint32_t pitch_changed = ch->fnum != fnum || ch->block != block;
    uint32_t level_changed = (ch->fnum >> 6) != (fnum >> 6) || ch->block != block;
#endif
    ch->ksv = ksv;
    ch->fnum = fnum;
    ch->block = block;
    if (rates_changed) {
        op_update_rates(&ch->op[0], ch);
        op_update_rates(&ch->op[1], ch);
    }
    if (level_changed) {
        op_update_ksl(&ch->op[0], ch);
        op_update_ksl(&ch->op[1], ch);
    }
    if (pitch_changed) {
        op_update_inc(&ch->op[0], ch);
        op_update_inc(&ch->op[1], ch);
    }
}

void opl2_fast_reset(opl2_fast_t *chip) {
    memset(chip, 0, sizeof(*chip));
    chip->noise = 1u;
    chip->trem_shift = 4u;
    chip->vib_shift = 1u;
    for (uint32_t c = 0u; c < 9u; ++c) {
        for (uint32_t i = 0u; i < 2u; ++i) {
#ifdef OPL2_COMPACT_TABLES
            chip->ch[c].op[i].wf = 0u;
#else
            chip->ch[c].op[i].wf_ptr = logsin_wf[0];
#endif
            chip->ch[c].op[i].eg_val = EG_MAX_VAL;
            chip->ch[c].op[i].eg_state = OPL2F_EG_OFF;
        }
    }
}

void opl2_fast_write(opl2_fast_t *chip, uint8_t reg, uint8_t val) {
    switch (reg & 0xF0u) {
    case 0x00u:
        if (reg == 0x01u) {
            chip->wfe = (val >> 5) & 1u;
        } else if (reg == 0x08u) {
            chip->nts = (val >> 6) & 1u;
        }
        break;

    case 0x20u:
    case 0x30u: {
        int8_t co = k_ad_ch_op[reg & 0x1Fu];
        if (co >= 0) {
            opl2f_ch_t *ch = &chip->ch[co >> 1];
            opl2f_op_t *op = &ch->op[co & 1];
            op->am      = (val >> 7) & 1u;
            op->vib     = (val >> 6) & 1u;
            op->sustain = (val >> 5) & 1u;
            op->ksr     = (val >> 4) & 1u;
            op->mult    = val & 0x0Fu;
            op_update_rates(op, ch);
            op_update_inc(op, ch);
        }
        break;
    }

    case 0x40u:
    case 0x50u: {
        int8_t co = k_ad_ch_op[reg & 0x1Fu];
        if (co >= 0) {
            opl2f_ch_t *ch = &chip->ch[co >> 1];
            opl2f_op_t *op = &ch->op[co & 1];
            op->ksl = (val >> 6) & 3u;
            op->tl  = val & 0x3Fu;
            op_update_ksl(op, ch);
        }
        break;
    }

    case 0x60u:
    case 0x70u: {
        int8_t co = k_ad_ch_op[reg & 0x1Fu];
        if (co >= 0) {
            opl2f_ch_t *ch = &chip->ch[co >> 1];
            opl2f_op_t *op = &ch->op[co & 1];
            op->ar = (val >> 4) & 0x0Fu;
            op->dr = val & 0x0Fu;
            op_update_rates(op, ch);
        }
        break;
    }

    case 0x80u:
    case 0x90u: {
        int8_t co = k_ad_ch_op[reg & 0x1Fu];
        if (co >= 0) {
            opl2f_ch_t *ch = &chip->ch[co >> 1];
            opl2f_op_t *op = &ch->op[co & 1];
            uint32_t sl = (val >> 4) & 0x0Fu;
            if (sl == 15u) {
                sl = 31u;
            }
#ifdef OPL2_COMPACT_TABLES
            op->sl = (uint8_t)sl;
#else
            op->sl_val = (sl << 4) << EG_FRAC_BITS;
#endif
            op->rr = val & 0x0Fu;
            op_update_rates(op, ch);
        }
        break;
    }

    case 0xA0u: {
        uint8_t ch_idx = reg & 0x0Fu;
        if (ch_idx < 9u) {
            opl2f_ch_t *ch = &chip->ch[ch_idx];
            ch_set_pitch(ch, (uint16_t)((ch->fnum & 0x300u) | val), ch->block, chip->nts);
        }
        break;
    }

    case 0xB0u: {
        if (reg == 0xBDu) {
            chip->trem_shift = (val & 0x80u) ? 2u : 4u;
            chip->vib_shift  = (val & 0x40u) ? 0u : 1u;
            chip->rhy = val;
            if (val & 0x20u) {
                if (val & 0x10u) { op_key_on(chip, 6u, &chip->ch[6].op[0], 2u); op_key_on(chip, 6u, &chip->ch[6].op[1], 2u); }
                else             { op_key_off(&chip->ch[6].op[0], 2u); op_key_off(&chip->ch[6].op[1], 2u); }
                if (val & 0x08u) { op_key_on(chip, 7u, &chip->ch[7].op[1], 2u); } else { op_key_off(&chip->ch[7].op[1], 2u); }
                if (val & 0x04u) { op_key_on(chip, 8u, &chip->ch[8].op[0], 2u); } else { op_key_off(&chip->ch[8].op[0], 2u); }
                if (val & 0x02u) { op_key_on(chip, 8u, &chip->ch[8].op[1], 2u); } else { op_key_off(&chip->ch[8].op[1], 2u); }
                if (val & 0x01u) { op_key_on(chip, 7u, &chip->ch[7].op[0], 2u); } else { op_key_off(&chip->ch[7].op[0], 2u); }
            } else {
                for (uint32_t c = 6u; c < 9u; ++c) {
                    op_key_off(&chip->ch[c].op[0], 2u);
                    op_key_off(&chip->ch[c].op[1], 2u);
                }
            }
            break;
        }
        uint8_t ch_idx = reg & 0x0Fu;
        if (ch_idx < 9u) {
            opl2f_ch_t *ch = &chip->ch[ch_idx];
            uint16_t fnum = (uint16_t)((ch->fnum & 0xFFu) | ((uint16_t)(val & 3u) << 8));
            ch_set_pitch(ch, fnum, (val >> 2) & 7u, chip->nts);
            if (val & 0x20u) {
                op_key_on(chip, ch_idx, &ch->op[0], 1u);
                op_key_on(chip, ch_idx, &ch->op[1], 1u);
            } else {
                op_key_off(&ch->op[0], 1u);
                op_key_off(&ch->op[1], 1u);
            }
        }
        break;
    }

    case 0xC0u: {
        uint8_t ch_idx = reg & 0x0Fu;
        if (ch_idx < 9u) {
            chip->ch[ch_idx].fb  = (val >> 1) & 7u;
            chip->ch[ch_idx].con = val & 1u;
        }
        break;
    }

    case 0xE0u:
    case 0xF0u: {
        int8_t co = k_ad_ch_op[reg & 0x1Fu];
        if (co >= 0 && chip->wfe) {
            opl2f_op_t *op = &chip->ch[co >> 1].op[co & 1];
#ifdef OPL2_COMPACT_TABLES
            op->wf = val & 3u;
#else
            op->wf_ptr = logsin_wf[val & 3u];
#endif
        }
        break;
    }

    default:
        break;
    }
}

/* Advance operator envelope by 1 block (16 samples) and return pre-shifted env << 3. */
#ifdef __arm__
__attribute__((section(".ramfunc")))
#endif
static inline uint32_t step_env_block(opl2f_op_t *op, uint32_t trem_val) {
    uint32_t eg = op->eg_val;
    uint8_t st = op->eg_state;

    if (st == OPL2F_EG_DECAY) {
        eg += op->dec_step;
#ifdef OPL2_COMPACT_TABLES
        uint32_t sl_thresh = (uint32_t)op->sl << (EG_FRAC_BITS + 4u);
#else
        uint32_t sl_thresh = op->sl_val;
#endif
        if (eg >= sl_thresh) {
            eg = sl_thresh;
            op->eg_state = op->sustain ? OPL2F_EG_SUSTAIN : OPL2F_EG_RELEASE;
        }
        op->eg_val = eg;
    } else if (st == OPL2F_EG_RELEASE) {
        eg += op->rel_step;
        if (eg >= EG_SILENT_VAL) {
            op->eg_val = EG_MAX_VAL;
            op->eg_state = OPL2F_EG_OFF;
            op->out = 0;
            return 0x1000u;
        }
        op->eg_val = eg;
    } else if (st == OPL2F_EG_ATTACK) {
        /* 2 sub-steps per 16-sample block track the true YM3812 exponential attack curve. */
        uint32_t half_step = (op->atk_step + 1u) >> 1;
        for (uint32_t s = 0u; s < 2u; ++s) {
#ifdef OPL2_COMPACT_TABLES
            uint32_t dec = mul_shift_add(half_step, (eg >> EG_FRAC_BITS) + 1u) >> 3;
#else
            uint32_t dec = (((eg >> EG_FRAC_BITS) + 1u) * half_step) >> 3;
#endif
            if (dec >= eg) {
                eg = 0u;
                op->eg_state = OPL2F_EG_DECAY;
                break;
            }
            eg -= dec;
        }
        op->eg_val = eg;
    } else if (st == OPL2F_EG_OFF) {
        return 0x1000u;
    }
    return ((eg >> EG_FRAC_BITS) + op->tl_ksl + (op->am ? trem_val : 0u)) << 3;
}

/* Fast log-sine + ~exprom lookup. */
static inline int32_t op_eval_wf(uint16_t wf, uint32_t env_sh3) {
    uint32_t lvl = (wf & 0x7FFFu) + env_sh3;
    if (lvl >= 0x0C00u) {
        return 0;
    }
    int32_t inv_mag = (int32_t)k_exprom_inv[lvl & 0xFFu] >> (lvl >> 8);
    return (wf & 0x8000u) ? inv_mag : ~inv_mag;
}

#ifdef OPL2_COMPACT_TABLES
static inline int32_t op_lookup_op(const opl2f_op_t *op, uint32_t phase_idx, uint32_t env_sh3) {
    return op_eval_wf(opl2_wf_eval(op->wf, phase_idx), env_sh3);
}
#else
static inline int32_t op_lookup_op(const opl2f_op_t *op, uint32_t phase_idx, uint32_t env_sh3) {
    return op_eval_wf(op->wf_ptr[phase_idx & 0x3FFu], env_sh3);
}
#endif

#if !defined(__arm__) && !(defined(__riscv) && defined(OPL2_COMPACT_TABLES))
__attribute__((noinline))
static void opl2_fm_ch16_c(const opl2_fm_args_t *args, int32_t *mix) {
    opl2f_op_t *mod = args->mod;
    opl2f_op_t *car = args->car;
    uint32_t env_m = args->env_pack & 0xFFFFu;
    uint32_t env_c = args->env_pack >> 16;
    uint32_t ph_m = mod->phase;
    uint32_t ph_c = car->phase;
    uint32_t inc_m = args->inc_m;
    uint32_t inc_c = args->inc_c;
    uint32_t fb_sh = args->fb_sh;

    if (env_m >= 0x0C00u) {
        ph_m += inc_m << 4;
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            mix[i] += op_lookup_op(car, ph_c >> 9, env_c);
            ph_c += inc_c;
        }
    } else if (fb_sh == 0u) {
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            int32_t m = op_lookup_op(mod, ph_m >> 9, env_m);
            ph_m += inc_m;
            mix[i] += op_lookup_op(car, (ph_c >> 9) + (uint32_t)m, env_c);
            ph_c += inc_c;
        }
    } else {
        int32_t o0 = mod->out;
        int32_t o1 = mod->prout;
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            uint32_t mp = (ph_m >> 9) + (uint32_t)((o0 + o1) >> fb_sh);
            int32_t m = op_lookup_op(mod, mp, env_m);
            ph_m += inc_m;
            o1 = o0;
            o0 = m;
            mix[i] += op_lookup_op(car, (ph_c >> 9) + (uint32_t)m, env_c);
            ph_c += inc_c;
        }
        mod->out = (int16_t)o0;
        mod->prout = (int16_t)o1;
    }
    mod->phase = ph_m;
    car->phase = ph_c;
}
#endif

#ifndef __arm__
__attribute__((noinline))
static void opl2_op_add16_c(const opl2_add_args_t *args, int32_t *mix) {
    opl2f_op_t *op = args->op;
    uint32_t env_sh3 = args->env_sh3;
    uint32_t ph = op->phase;
    uint32_t inc = args->inc;
    uint32_t fb_sh = args->fb_sh;

    if (fb_sh == 0u) {
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            mix[i] += op_lookup_op(op, ph >> 9, env_sh3);
            ph += inc;
        }
    } else {
        int32_t o0 = op->out;
        int32_t o1 = op->prout;
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            uint32_t p = (ph >> 9) + (uint32_t)((o0 + o1) >> fb_sh);
            int32_t v = op_lookup_op(op, p, env_sh3);
            ph += inc;
            o1 = o0;
            o0 = v;
            mix[i] += v;
        }
        op->out = (int16_t)o0;
        op->prout = (int16_t)o1;
    }
    op->phase = ph;
}
#endif

/* Rhythm mode (channels 6..8) stays in Flash to preserve SRAM stack headroom. */
__attribute__((noinline))
static void render_rhythm16(opl2_fast_t *chip, uint32_t trem, int32_t *bass, int32_t *snare, int32_t *tom) {
    opl2f_op_t *bd_m = &chip->ch[6].op[0];
    opl2f_op_t *bd_c = &chip->ch[6].op[1];
    opl2f_op_t *hh   = &chip->ch[7].op[0];
    opl2f_op_t *sd   = &chip->ch[7].op[1];
    opl2f_op_t *tt   = &chip->ch[8].op[0];
    opl2f_op_t *tc   = &chip->ch[8].op[1];

    uint32_t env_bd_m = step_env_block(bd_m, trem);
    uint32_t env_bd_c = step_env_block(bd_c, trem);
    uint32_t env_hh   = step_env_block(hh, trem);
    uint32_t env_sd   = step_env_block(sd, trem);
    uint32_t env_tt   = step_env_block(tt, trem);
    uint32_t env_tc   = step_env_block(tc, trem);

    if (bd_c->eg_state == OPL2F_EG_OFF) {
        chip->active_mask &= (uint16_t)~(1u << 6);
    }
    if (hh->eg_state == OPL2F_EG_OFF && sd->eg_state == OPL2F_EG_OFF) {
        chip->active_mask &= (uint16_t)~(1u << 7);
    }
    if (tt->eg_state == OPL2F_EG_OFF && tc->eg_state == OPL2F_EG_OFF) {
        chip->active_mask &= (uint16_t)~(1u << 8);
    }

    uint32_t n = chip->noise;
    uint32_t bd_fb_sh = chip->ch[6].fb ? (9u - chip->ch[6].fb) : 0u;
    int32_t bd_o0 = bd_m->out;
    int32_t bd_o1 = bd_m->prout;

    for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
        /* Advance the 23-bit YM3812 LFSR in 9-bit parallel steps to match 49.7 kHz rate. */
        for (uint32_t step = 0u; step < OPL2_RHY_LFSR_STEPS; ++step) {
            uint32_t fb = ((n >> 14) ^ n) & 0x1FFu;
            n = (n >> 9) | (fb << 14);
        }

        /* Real YM3812 phase-bit XOR between Hi-Hat (op 13) and Top Cymbal (op 17). */
        uint32_t hh_ph = hh->phase >> 9;
        uint32_t tc_ph = tc->phase >> 9;
        hh->phase += hh->phase_inc;
        tc->phase += tc->phase_inc;
        uint32_t hh_b8 = (hh_ph >> 8) & 1u;
        uint32_t rm_xor = (((hh_ph >> 2) ^ (hh_ph >> 7))
                         | ((hh_ph >> 3) ^ (tc_ph >> 5))
                         | ((tc_ph >> 3) ^ (tc_ph >> 5))) & 1u;

        if (env_bd_c < 0x0C00u) {
            int32_t bdm = 0;
            if (env_bd_m < 0x0C00u) {
                uint32_t mp = bd_m->phase >> 9;
                if (bd_fb_sh) {
                    mp += (uint32_t)((bd_o0 + bd_o1) >> bd_fb_sh);
                }
                bd_o1 = bd_o0;
                bd_o0 = op_lookup_op(bd_m, mp, env_bd_m);
                bdm = bd_o0;
            }
            bd_m->phase += bd_m->phase_inc;
            uint32_t ph = (bd_c->phase >> 9) + (chip->ch[6].con ? 0u : (uint32_t)bdm);
            bd_c->phase += bd_c->phase_inc;
            bass[i] += op_lookup_op(bd_c, ph, env_bd_c) * 2;
        }
        if (env_hh < 0x0C00u) {
            uint32_t ph = (rm_xor << 9) | ((rm_xor ^ (n & 1u)) ? 0xD0u : 0x34u);
            snare[i] += op_lookup_op(hh, ph, env_hh) * 2;
        }
        if (env_sd < 0x0C00u) {
            uint32_t ph = (hh_b8 << 9) | ((hh_b8 ^ (n & 1u)) << 8);
            snare[i] += op_lookup_op(sd, ph, env_sd) * 2;
        }
        if (env_tt < 0x0C00u) {
            tom[i] += op_lookup_op(tt, tt->phase >> 9, env_tt) * 2;
            tt->phase += tt->phase_inc;
        }
        if (env_tc < 0x0C00u) {
            uint32_t ph = (rm_xor << 9) | 0x100u;
            tom[i] += op_lookup_op(tc, ph, env_tc) * 2;
        }
    }
    bd_m->out = (int16_t)bd_o0;
    bd_m->prout = (int16_t)bd_o1;
    chip->noise = n;
}

static inline void advance_lfo(opl2_fast_t *chip) {
    /* Update LFOs once per 16-sample block.
     * Tremolo: 49716 / 64 = 776.8 steps/s (210 steps = 3.70 Hz).
     * Vibrato: 49716 / 1024 = 48.55 steps/s (8 steps = 6.07 Hz).
     */
    chip->trem_acc = (uint16_t)(chip->trem_acc + 777u);
    if (chip->trem_acc >= OPL2_BLOCKS_PER_SEC) {
        chip->trem_acc = (uint16_t)(chip->trem_acc - OPL2_BLOCKS_PER_SEC);
        uint8_t tp = (uint8_t)(chip->trem_pos + 1u);
        if (tp >= 210u) { tp = 0u; }
        chip->trem_pos = tp;
        uint8_t tri = (tp < 105u) ? tp : (uint8_t)(210u - tp);
        chip->trem_val = (uint8_t)(tri >> chip->trem_shift);
    }
    chip->vib_acc = (uint16_t)(chip->vib_acc + 49u);
    if (chip->vib_acc >= OPL2_BLOCKS_PER_SEC) {
        chip->vib_acc = (uint16_t)(chip->vib_acc - OPL2_BLOCKS_PER_SEC);
        chip->vib_pos = (uint8_t)((chip->vib_pos + 1u) & 7u);
    }
}

static inline int32_t vibrato_base(const opl2_fast_t *chip, const opl2f_ch_t *ch) {
    uint32_t pos = chip->vib_pos;
    if ((pos & 3u) == 0u) { return 0; }
    int32_t range = (ch->fnum >> 7) & 7u;
    if (pos & 1u) { range >>= 1; }
    range >>= chip->vib_shift;
    if (pos & 4u) { range = -range; }
    return (range * (1 << ch->block)) >> 1;
}

static inline void render_melodic16(opl2_fast_t *chip, uint32_t c, int32_t *mix) {
    uint32_t trem = chip->trem_val;
    opl2f_ch_t *ch = &chip->ch[c];
    opl2f_op_t *mod = &ch->op[0];
    opl2f_op_t *car = &ch->op[1];

    uint32_t env_m = step_env_block(mod, trem);
    uint32_t env_c = step_env_block(car, trem);

    if (car->eg_state == OPL2F_EG_OFF && (!ch->con || mod->eg_state == OPL2F_EG_OFF)) {
        chip->active_mask &= (uint16_t)~(1u << c);
        return;
    }

    uint32_t inc_m = mod->phase_inc;
    uint32_t inc_c = car->phase_inc;
    if (mod->vib | car->vib) {
        int32_t vbase = vibrato_base(chip, ch);
        if (mod->vib) { inc_m += opl2_vib_delta(vbase, mod->mult); }
        if (car->vib) { inc_c += opl2_vib_delta(vbase, car->mult); }
    }

    if (ch->con) {
        if (env_m < 0x0C00u) {
            opl2_add_args_t a = { mod, env_m, inc_m, ch->fb ? (9u - ch->fb) : 0u };
#ifdef __arm__
            opl2_op_add16_m0(&a, mix, k_exprom_inv);
#else
            opl2_op_add16_c(&a, mix);
#endif
        } else {
            mod->phase += inc_m << 4;
        }
        if (env_c < 0x0C00u) {
            opl2_add_args_t a = { car, env_c, inc_c, 0u };
#ifdef __arm__
            opl2_op_add16_m0(&a, mix, k_exprom_inv);
#else
            opl2_op_add16_c(&a, mix);
#endif
        } else {
            car->phase += inc_c << 4;
        }
    } else if (env_c < 0x0C00u) {
        opl2_fm_args_t args = {
            .mod = mod,
            .car = car,
            .env_pack = (env_c << 16) | (env_m & 0xFFFFu),
            .inc_m = inc_m,
            .inc_c = inc_c,
            .fb_sh = ch->fb ? (9u - ch->fb) : 0u
        };
#ifdef __arm__
        opl2_fm_ch16_m0(&args, mix, k_exprom_inv);
#elif defined(__riscv) && defined(OPL2_COMPACT_TABLES)
        opl2_fm_ch16_rv32(&args, mix, k_logsin_q, k_exprom_inv);
#else
        opl2_fm_ch16_c(&args, mix);
#endif
    } else {
        mod->phase += inc_m << 4;
        car->phase += inc_c << 4;
    }
}

__attribute__((noinline))
void opl2_fast_render16(opl2_fast_t *chip, int16_t out[OPL2F_BLOCK_SAMPLES]) {
    int32_t mix[OPL2F_BLOCK_SAMPLES];
    for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
        mix[i] = 0;
    }

    advance_lfo(chip);

    uint32_t active = chip->active_mask;
    if (active == 0u) {
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            out[i] = 0;
        }
        return;
    }

    uint32_t trem = chip->trem_val;
    uint32_t melodic_mask = active & ((chip->rhy & 0x20u) ? 0x003Fu : 0x01FFu);

    for (uint32_t c = 0u; melodic_mask != 0u; ++c, melodic_mask >>= 1) {
        if ((melodic_mask & 1u) == 0u) {
            continue;
        }
        render_melodic16(chip, c, mix);
    }

    if ((chip->rhy & 0x20u) && (active & 0x01C0u)) {
        render_rhythm16(chip, trem, mix, mix, mix);
    }

    for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
        int32_t s = mix[i];
        if ((int32_t)(int16_t)s != s) {
            s = (s < 0) ? -32768 : 32767;
        }
        out[i] = (int16_t)s;
    }
}

#ifdef SND2LPT_OPL3
#include "opl3_fast.inc"
#endif

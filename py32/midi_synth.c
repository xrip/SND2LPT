/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* 24-voice General MIDI wavetable and drum synthesizer at 24 kHz for PY32F003. */

#include <stddef.h>
#include "midi_synth.h"
#if defined(MIDI_COMPACT_LOG)
#include "midi_waves_log.h"
#else
#include "midi_waves.h"
#endif

extern void *memset(void *dst, int c, size_t n);

#define DRUM_BODY_GAIN   96u
#define DRUM_PUNCH_GAIN  64u
#define DRUM_INC_SNARE   32212255u
#define DRUM_INC_RIDE    89478485u
#define DRUM_INC_COWBELL 143165577u
#define MIDI_NOISE_INIT  0x7EC80000u

enum {
    DRUM_T_KICK = 0,
    DRUM_T_SNARE,
    DRUM_T_STICK,
    DRUM_T_CLAP,
    DRUM_T_TOM,
    DRUM_T_HIHAT_C,
    DRUM_T_HIHAT_O,
    DRUM_T_CRASH,
    DRUM_T_RIDE,
    DRUM_T_COWBELL,
    DRUM_T_GENERIC
};

/* GM percussion map for MIDI notes 35..81. */
static const uint8_t k_drum_type_map[47] = {
    DRUM_T_KICK, DRUM_T_KICK, DRUM_T_STICK, DRUM_T_SNARE, DRUM_T_CLAP,
    DRUM_T_SNARE, DRUM_T_TOM, DRUM_T_HIHAT_C, DRUM_T_TOM, DRUM_T_HIHAT_C,
    DRUM_T_TOM, DRUM_T_HIHAT_O, DRUM_T_TOM, DRUM_T_TOM, DRUM_T_CRASH,
    DRUM_T_TOM, DRUM_T_RIDE, DRUM_T_CRASH, DRUM_T_RIDE, DRUM_T_GENERIC,
    DRUM_T_CRASH, DRUM_T_COWBELL, DRUM_T_CRASH, DRUM_T_GENERIC, DRUM_T_RIDE,
    DRUM_T_TOM, DRUM_T_TOM, DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_TOM,
    DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_COWBELL, DRUM_T_COWBELL, DRUM_T_GENERIC,
    DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_GENERIC,
    DRUM_T_STICK, DRUM_T_STICK, DRUM_T_STICK, DRUM_T_GENERIC, DRUM_T_GENERIC,
    DRUM_T_GENERIC, DRUM_T_GENERIC
};

static const uint8_t k_drum_decay[11] = {
    11, 10, 7, 9, 10, 8, 11, 13, 12, 9, 9
};

/* GM program (0..127) -> waveform index: 0=Sine, 1=Piano, 2=Strings, 3=Brass, 4=Guitar, 5=Organ. */
static const uint8_t k_gm_wave[128] = {
    1, 1, 1, 1, 1, 1, 4, 4,   /* 0..7   Piano / Harpsichord / Clav */
    0, 1, 0, 0, 1, 1, 1, 1,   /* 8..15  Chromatic Percussion       */
    5, 5, 5, 5, 5, 5, 3, 5,   /* 16..23 Organ / Accordion          */
    1, 1, 1, 4, 4, 4, 4, 4,   /* 24..31 Guitar                     */
    1, 1, 4, 1, 4, 4, 4, 4,   /* 32..39 Bass                       */
    2, 2, 2, 2, 2, 1, 1, 0,   /* 40..47 Strings / Harp / Timpani   */
    2, 2, 2, 2, 2, 0, 2, 3,   /* 48..55 Ensemble / Choir           */
    3, 3, 3, 3, 3, 3, 3, 3,   /* 56..63 Brass                      */
    3, 3, 3, 3, 3, 3, 3, 3,   /* 64..71 Reed                       */
    0, 0, 0, 0, 0, 0, 0, 0,   /* 72..79 Pipe / Flute / Ocarina     */
    4, 3, 0, 2, 4, 0, 5, 4,   /* 80..87 Synth Lead                 */
    0, 2, 2, 2, 2, 2, 2, 2,   /* 88..95 Synth Pad                  */
    1, 2, 1, 2, 1, 0, 2, 3,   /* 96..103 Synth Effects             */
    4, 1, 1, 1, 1, 3, 2, 3,   /* 104..111 Ethnic                   */
    1, 1, 1, 1, 0, 0, 0, 0,   /* 112..119 Percussive               */
    4, 0, 0, 0, 1, 0, 0, 0    /* 120..127 Sound Effects            */
};

typedef struct {
    uint8_t attack_shift;
    uint8_t decay_shift;
    uint8_t sustain_level;
    uint8_t gain;
} gm_env_t;

static const gm_env_t k_gm_env[128] = {
    {0, 7,   0,  74}, {0, 7,   0,  79}, {0, 7,   0, 108}, {0, 7,   0, 106},
    {0, 7,   0, 114}, {0, 7, 121,  68}, {0, 7,   0,  80}, {0, 7, 111, 103},
    {0, 7,   0, 119}, {0, 7,   0, 132}, {0, 7,   0, 135}, {0, 7,   0, 117},
    {0, 7,   0, 101}, {0, 7,   0, 154}, {0, 7,   0,  67}, {0, 7,   0, 139},
    {0, 5, 196,  77}, {0, 2, 200, 161}, {0, 3, 196, 152}, {2, 4, 199,  63},
    {2, 6, 197,  84}, {0, 7, 196, 138}, {1, 7, 194,  95}, {1, 7, 196, 123},
    {0, 7,   0, 110}, {0, 7,   0, 121}, {0, 7,   0, 146}, {0, 7,   0, 113},
    {0, 7,   0, 115}, {0, 7, 194, 113}, {0, 7, 193, 114}, {0, 7,   0, 131},
    {0, 7, 150, 156}, {0, 7, 165, 130}, {0, 7, 167, 116}, {0, 7,   0, 103},
    {0, 7, 145, 158}, {0, 7, 145, 143}, {0, 7, 121, 148}, {0, 7, 157, 130},
    {1, 7, 196,  98}, {1, 7, 196, 116}, {1, 7, 196, 109}, {1, 7, 196, 111},
    {1, 7, 196,  82}, {0, 7,   0, 172}, {0, 7,   0, 183}, {0, 7,   0,  93},
    {2, 7, 196, 109}, {3, 7, 194, 110}, {2, 7, 198, 100}, {1, 7, 196,  89},
    {1, 7, 196, 158}, {0, 7, 183, 122}, {1, 7, 192, 117}, {0, 7,   0, 205},
    {0, 7, 196, 151}, {0, 7, 197, 121}, {0, 7, 194, 166}, {0, 7, 194,  94},
    {0, 7, 194, 108}, {0, 7, 194, 169}, {0, 7, 189, 109}, {0, 7, 186, 128},
    {1, 6, 196, 122}, {0, 7, 193, 157}, {0, 7, 196, 100}, {0, 7, 191, 116},
    {0, 7, 196, 148}, {0, 7, 196, 121}, {0, 7, 196, 133}, {1, 7, 194, 124},
    {0, 7, 196, 122}, {0, 7, 197, 147}, {0, 7, 194, 100}, {0, 7, 195, 133},
    {0, 7, 196, 130}, {0, 7, 196, 107}, {2, 7, 196, 159}, {0, 7, 194, 171},
    {0, 7, 194, 126}, {0, 7, 194, 174}, {0, 7, 197, 168}, {0, 7, 191, 164},
    {0, 7, 192, 132}, {0, 7, 196, 160}, {0, 7, 189, 171}, {0, 7, 192, 131},
    {0, 7, 174, 106}, {3, 2, 200,  82}, {0, 7, 188,  98}, {2, 7, 196, 164},
    {1, 7, 182, 108}, {3, 7, 125, 107}, {1, 7, 183, 149}, {3, 7, 189, 113},
    {0, 7,   0, 160}, {1, 7, 186,  77}, {0, 7,   0, 155}, {0, 7, 176, 199},
    {0, 7,   0, 162}, {3, 2, 200,  62}, {0, 7, 181, 189}, {0, 7, 196, 120},
    {0, 7,   0,  97}, {0, 7,   0, 157}, {0, 7,   0, 170}, {0, 7,   0, 137},
    {0, 7,   0, 165}, {0, 7, 196, 139}, {1, 7, 196, 112}, {1, 7, 194, 152},
    {0, 7,   0,  89}, {0, 7,   0, 205}, {0, 7,   0,  93}, {0, 7,   0, 183},
    {0, 7,   0, 154}, {0, 7,   0, 163}, {0, 7,   0, 163}, {3, 2,   0, 126},
    {0, 7,   0,  81}, {0, 7,   0,  43}, {3, 7,   0, 154}, {0, 7,   0, 115},
    {0, 2, 200,  91}, {3, 7, 200, 173}, {3, 2, 200, 205}, {0, 7,   0, 205}
};

/* Roland MT-32 ROM preset (0..127) -> closest General MIDI program (0..127). */
static const uint8_t k_mt32_to_gm[128] = {
      0,   1,   2,   4,   5,   5,   4,   3,  /*   0..7   Piano              */
     16,  17,  18,  16,  19,  19,  20,  21,  /*   8..15  Organ / Accordion  */
      6,   6,   6,   7,   7,   7,   8,   8,  /*  16..23  Harpsi / Clav / Cel*/
     62,  63,  62,  63,  38,  39,  38,  39,  /*  24..31  Syn Brass / Bass   */
     88,  89,  52,  92,  97,  99,  98,  54,  /*  32..39  Synth Pads / FX    */
     98,  96,  68, 102,  81, 101,  88,  80,  /*  40..47  Synth / Lead       */
     48,  48,  49,  45,  40,  40,  42,  42,  /*  48..55  Strings            */
     43,  46,  46,  24,  25,  26,  27, 104,  /*  56..63  Bass / Harp / Gtr  */
     32,  32,  33,  34,  36,  37,  35,  35,  /*  64..71  Bass               */
     73,  73,  72,  72,  74,  75,  64,  65,  /*  72..79  Pipe / Sax         */
     66,  67,  71,  71,  68,  69,  70,  22,  /*  80..87  Reed / Harmonica   */
     56,  56,  57,  57,  60,  60,  58,  61,  /*  88..95  Brass              */
     61,  11,  11,  12, 112,   9,  14,  13,  /*  96..103 Brass / Mallet     */
     12, 107, 109,  77,  78,  78,  76,  75,  /* 104..111 Ethnic / Pipe      */
     47, 117, 118, 115, 118, 116, 116, 119,  /* 112..119 Tuned Percussion   */
    115, 112,  55, 124, 123,  55,  98, 115   /* 120..127 Sound Effects      */
};

static inline uint8_t default_bend_range(uint8_t mt32_mode) {
    return mt32_mode ? 12u : 2u;
}

/* Pitch bend +/-12 semitones in Q14 (16384 = unity). */
static const uint16_t k_pitch_bend_q14[25] = {
     8192u,  8679u,  9195u,  9742u, 10321u, 10935u, 11585u, 12274u, 13004u, 13777u,
    14596u, 15464u, 16384u, 17358u, 18390u, 19484u, 20643u, 21870u, 23170u, 24548u,
    26008u, 27554u, 29193u, 30929u, 32768u
};

#if !defined(MIDI_COMPACT_LOG)
/* Precomputed 32-bit phase increments for MIDI notes 0..127 at 24,000 Hz. */
static const uint32_t k_note_phase_inc[128] = {
       1463116u,    1550118u,    1642292u,    1739948u,    1843411u,    1953026u,    2069159u,    2192197u,
       2322552u,    2460658u,    2606977u,    2761996u,    2926232u,    3100235u,    3284585u,    3479896u,
       3686822u,    3906052u,    4138318u,    4384395u,    4645104u,    4921317u,    5213953u,    5523991u,
       5852465u,    6200470u,    6569170u,    6959793u,    7373644u,    7812103u,    8276635u,    8768789u,
       9290209u,    9842633u,   10427907u,   11047982u,   11704930u,   12400941u,   13138339u,   13919586u,
      14747287u,   15624207u,   16553270u,   17537579u,   18580418u,   19685267u,   20855814u,   22095965u,
      23409859u,   24801882u,   26276679u,   27839171u,   29494575u,   31248413u,   33106541u,   35075158u,
      37160835u,   39370534u,   41711627u,   44191930u,   46819719u,   49603764u,   52553357u,   55678342u,
      58989149u,   62496826u,   66213081u,   70150316u,   74321671u,   78741067u,   83423255u,   88383859u,
      93639437u,   99207528u,  105106715u,  111356685u,  117978298u,  124993653u,  132426162u,  140300631u,
     148643341u,  157482134u,  166846509u,  176767719u,  187278874u,  198415056u,  210213429u,  222713370u,
     235956596u,  249987305u,  264852324u,  280601263u,  297286682u,  314964268u,  333693018u,  353535438u,
     374557749u,  396830112u,  420426858u,  445426740u,  471913192u,  499974611u,  529704648u,  561202526u,
     594573365u,  629928537u,  667386037u,  707070876u,  749115498u,  793660223u,  840853716u,  890853480u,
     943826385u,  999949222u, 1059409297u, 1122405052u, 1189146729u, 1259857073u, 1334772074u, 1414141751u,
    1498230996u, 1587320447u, 1681707432u, 1781706960u, 1887652769u, 1999898444u, 2118818594u, 2244810104u
};

static inline uint32_t midi_mul(uint32_t a, uint32_t b) {
    return a * b;
}

/* Inline de Bruijn CTZ avoids __ctzsi2 libcall on ARMv6-M (input must be nonzero). */
static const uint8_t k_debruijn_ctz[32] = {
     0,  1, 28,  2, 29, 14, 24,  3, 30, 22, 20, 15, 25, 17,  4,  8,
    31, 27, 13, 23, 21, 19, 16,  7, 26, 12, 18,  6, 11,  5, 10,  9
};

static inline uint32_t midi_ctz32(uint32_t x) {
    return k_debruijn_ctz[((uint32_t)(x & (0u - x)) * 0x077CB531u) >> 27];
}
#else
/* Multiply-free CTZ for RV32EC (input must be nonzero). */
__attribute__((noinline))
static uint32_t midi_ctz32(uint32_t x) {
    uint32_t n = 0u;
    if ((x & 0x0000FFFFu) == 0u) { n += 16u; x >>= 16; }
    if ((x & 0x000000FFu) == 0u) { n +=  8u; x >>=  8; }
    if ((x & 0x0000000Fu) == 0u) { n +=  4u; x >>=  4; }
    if ((x & 0x00000003u) == 0u) { n +=  2u; x >>=  2; }
    return n + ((x & 1u) ^ 1u);
}

/* Shift-add multiply for rare control-path updates (avoids __mulsi3/__muldi3). */
__attribute__((noinline))
static uint32_t midi_mul_u32_u16(uint32_t a, uint32_t b) {
    uint32_t res = 0u;
    while (b != 0u) {
        if ((b & 1u) != 0u) { res += a; }
        a <<= 1;
        b >>= 1;
    }
    return res;
}

static inline uint32_t midi_mul(uint32_t a, uint32_t b) {
    return midi_mul_u32_u16(a, b);
}

static uint32_t note_base_inc(uint8_t note) {
    uint32_t n = note & 0x7Fu;
    uint32_t oct = 0u;
    while (n >= 12u) { n -= 12u; oct++; }
    uint32_t top = k_midi_note_top12[n];
    if (oct >= 10u) { return top; }
    uint32_t sh = 10u - oct;
    return (top + (1u << (sh - 1u))) >> sh;
}
#endif

static inline int16_t midi_sat_s16(int32_t x) {
    if (x > 32767) { return 32767; }
    if (x < -32768) { return -32768; }
    return (int16_t)x;
}

#if !defined(MIDI_COMPACT_LOG)
static inline uint16_t pan_left_q8(uint8_t pan) {
    if (pan <= 64u) { return 256u; }
    uint32_t x = 127u - (uint32_t)pan;
    return (uint16_t)((x << 2) + ((x + 8u) >> 4));
}

static inline uint16_t pan_right_q8(uint8_t pan) {
    return (pan >= 64u) ? 256u : (uint16_t)((uint32_t)pan << 2);
}
#endif

static uint16_t calc_pitch_bend_q14(uint32_t bend, uint8_t bend_range) {
    if (bend == 8192u || bend_range == 0u) {
        return 16384u;
    }
    int32_t diff = (int32_t)bend - 8192;
    uint32_t mag = (uint32_t)(diff < 0 ? -diff : diff);
    int32_t delta = (int32_t)midi_mul(mag, (uint32_t)bend_range);
    if (diff < 0) { delta = -delta; }
    int32_t pos = 3072 + ((delta + 16) >> 5);
    if (pos <= 0) {
        return k_pitch_bend_q14[0];
    }
    if (pos >= 6144) {
        return k_pitch_bend_q14[24];
    }
    uint32_t idx = (uint32_t)pos >> 8;
    uint32_t frac = (uint32_t)pos & 255u;
    uint32_t a = k_pitch_bend_q14[idx];
    uint32_t b = k_pitch_bend_q14[idx + 1u];
    return (uint16_t)(a + (midi_mul(b - a, frac) >> 8));
}

static uint32_t calc_note_inc(uint8_t note, uint16_t pitch_q14) {
#if defined(MIDI_COMPACT_LOG)
    uint32_t base = note_base_inc(note);
    if (pitch_q14 == 16384u) {
        return base;
    }
    /* Split keeps both products in uint32_t without __muldi3. */
    return (midi_mul(base >> 15, pitch_q14) << 1) +
           (midi_mul(base & 0x7FFFu, pitch_q14) >> 14);
#else
    uint32_t base = k_note_phase_inc[note & 0x7Fu];
    if (pitch_q14 == 16384u) {
        return base;
    }
    return (uint32_t)(((uint64_t)base * (uint64_t)pitch_q14) >> 14);
#endif
}

/* Gently trim deep sub-bass below C4 so low notes stay balanced against midrange. */
static uint32_t note_gain_q8(uint8_t note, uint8_t wave_id) {
    if (note >= 60u) { return 256u; }
    uint32_t floor_q8 = (wave_id == 0u) ? 102u : 154u;
    if (note <= 24u) { return floor_q8; }
    uint32_t span = 256u - floor_q8;
    return floor_q8 + (midi_mul(midi_mul((uint32_t)(note - 24u), span), 114u) >> 12);
}

static inline uint32_t chan_level(const midi_channel_t *c) {
    return midi_mul((uint32_t)c->volume, (uint32_t)c->expression) >> 7;
}

static inline void set_gain_ramp(midi_voice_t *v) {
#if defined(MIDI_COMPACT_LOG)
    int32_t target_q4 = (int32_t)k_midi_vel_log[v->velocity] << 4;
    int32_t diff = target_q4 - (int32_t)v->u.mel.log_gain_q4;
    if (diff > -256 && diff < 256) {
        v->u.mel.log_gain_q4 = (uint16_t)target_q4;
        v->u.mel.log_ginc = 0;
    } else {
        v->u.mel.log_ginc = (int16_t)((diff + (diff < 0 ? 255 : 0)) >> 8);
    }
#else
    v->u.mel.gain_inc = (((int32_t)v->velocity << 8) - v->u.mel.gain_q8) >> 8;
#endif
}

static inline uint8_t scale_sustain(uint8_t vel, uint8_t sustain_level) {
    return (uint8_t)(midi_mul(midi_mul((uint32_t)vel, (uint32_t)sustain_level), 328u) >> 16);
}

static uint8_t melodic_velocity(const midi_synth_t *m, uint8_t ch, uint8_t note,
                                uint8_t vel, uint8_t wave_id) {
    const midi_channel_t *c = &m->chan[ch];
    const gm_env_t *env = &k_gm_env[c->program & 0x7Fu];
    uint32_t v = midi_mul(chan_level(c), (uint32_t)vel) >> 7;
    v = midi_mul(v, (uint32_t)env->gain) >> 7;
    if (note < 60u) {
        v = midi_mul(v, note_gain_q8(note, wave_id)) >> 8;
    }
    return (v > 255u) ? 255u : (uint8_t)v;
}

static inline void midi_set_bend_range(midi_synth_t *m, uint8_t range) {
    for (uint8_t i = 0u; i < MIDI_CHANNELS; ++i) {
        m->chan[i].bend_range = range;
    }
}

static void reset_channel_controllers(midi_synth_t *m, uint8_t ch) {
    m->chan[ch].pitch_q14 = 16384u;
    m->chan[ch].expression = 127u;
    m->chan[ch].bend_range = default_bend_range(m->mt32_mode);
    m->chan[ch].rpn_flags = 0u;
    m->sustain_mask &= (uint16_t)~(1u << ch);
}

void midi_synth_reset(midi_synth_t *m) {
    memset(m, 0, sizeof(*m));
    m->noise_seed = MIDI_NOISE_INIT;
    for (uint8_t i = 0u; i < MIDI_CHANNELS; ++i) {
        m->chan[i].volume = 100u;
        m->chan[i].pan = 64u;
        reset_channel_controllers(m, i);
    }
}

#if defined(MIDI_COMPACT_LOG)
/* Return slot index directly so 24-byte midi_voice_t never triggers pointer division. */
static int32_t find_voice_slot(midi_synth_t *m, uint8_t ch, uint8_t note) {
    for (uint32_t mask = m->active_mask; mask; mask &= mask - 1u) {
        uint32_t idx = midi_ctz32(mask);
        if (m->voice[idx].channel == ch && m->voice[idx].note == note) {
            return (int32_t)idx;
        }
    }
    return -1;
}

static inline void update_rank(midi_synth_t *m, uint32_t slot) {
    (void)m;
    (void)slot;
}
#else
static midi_voice_t *find_voice(midi_synth_t *m, uint8_t ch, uint8_t note) {
#if defined(__arm__) && !defined(MIDI_REFERENCE)
    _Static_assert(sizeof(midi_voice_t) == 32 && offsetof(midi_voice_t, channel) == 0 &&
                   offsetof(midi_voice_t, note) == 1, "MIDI key layout");
    extern midi_voice_t *midi_find_m0(midi_voice_t *, uint32_t, uint32_t);
    return midi_find_m0(m->voice, m->active_mask, ch | ((uint32_t)note << 8));
#else
    for (uint32_t mask = m->active_mask; mask; mask &= mask - 1u) {
        midi_voice_t *v = &m->voice[midi_ctz32(mask)];
        if (v->channel == ch && v->note == note) return v;
    }
    return NULL;
#endif
}

/* The index breaks equal-score ties in the same order as the linear scan. */
static inline __attribute__((always_inline)) void update_rank(midi_synth_t *m, uint32_t slot) {
    const midi_voice_t *v = &m->voice[slot];
    uint32_t group = v->channel == 9u ? 2u : (v->sustain_level || v->attack_target);
    uint32_t score = (group << 8) | v->velocity;
    m->rank_key[slot] = (score << 21) | (slot << 16) | ((uint32_t)v->note << 8) | v->channel;
}
#endif

static uint32_t alloc_voice_slot(midi_synth_t *m, uint8_t ch, uint8_t note) {
    const uint32_t valid_mask = (1u << MIDI_MAX_VOICES) - 1u;
#if defined(__arm__) && !defined(MIDI_REFERENCE) && !defined(MIDI_COMPACT_LOG)
    _Static_assert(MIDI_MAX_VOICES == 24, "MIDI rank table layout");
    extern uint32_t midi_choose_m0(const uint32_t *, uint32_t);
    if (m->active_mask == valid_mask) {
        return midi_choose_m0(m->rank_key, ch | ((uint32_t)note << 8));
    }
#endif
#if defined(MIDI_COMPACT_LOG)
    int32_t prev = find_voice_slot(m, ch, note);
    if (prev >= 0) {
        m->active_mask &= ~(1u << (uint32_t)prev);
    }
#else
    midi_voice_t *previous = find_voice(m, ch, note);
    if (previous) {
        m->active_mask &= ~(1u << (previous - m->voice));
    }
#endif
    uint32_t free_mask = (~m->active_mask) & valid_mask;
#if defined(__arm__) && !defined(MIDI_REFERENCE) && !defined(MIDI_COMPACT_LOG)
    return midi_ctz32(free_mask);
#else
    if (free_mask != 0u) {
        return midi_ctz32(free_mask);
    }
    /* Steal the quietest releasing melodic voice first, then the quietest melodic voice. */
    uint32_t best = 0u;
    uint32_t best_score = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < MIDI_MAX_VOICES; ++i) {
        const midi_voice_t *v = &m->voice[i];
        uint32_t score = (uint32_t)v->velocity;
        if (v->channel == 9u) {
            score += 512u;
        } else if (v->sustain_level != 0u || v->attack_target != 0u) {
            score += 256u;
        }
        if (score < best_score) {
            best_score = score;
            best = i;
        }
    }
    return best;
#endif
}

static void release_voice(midi_synth_t *m, uint32_t slot) {
    midi_voice_t *v = &m->voice[slot];
    if (v->channel == 9u) {
        m->active_mask &= ~(1u << slot);
    } else {
        v->attack_target = 0u;
        v->sustain_level = 0u;
        v->decay_shift = 2u;
        if (v->velocity > 0u) {
            v->velocity = (uint8_t)(v->velocity - ((v->velocity >> 2) | 1u));
        }
        set_gain_ramp(v);
        update_rank(m, slot);
    }
}

static void update_channel_gain(midi_synth_t *m, uint8_t ch) {
    const gm_env_t *env = &k_gm_env[m->chan[ch].program & 0x7Fu];
    uint16_t sustain_bit = (uint16_t)(1u << ch);
    uint32_t mask = m->active_mask;
    while (mask != 0u) {
        uint32_t i = midi_ctz32(mask);
        mask &= ~(1u << i);
        midi_voice_t *v = &m->voice[i];
        if (v->channel != ch) {
            continue;
        }
        if (ch == 9u) {
            v->velocity = (uint8_t)(midi_mul(chan_level(&m->chan[ch]), (uint32_t)v->velocity_base) >> 7);
        } else {
            uint8_t nv = melodic_velocity(m, ch, v->note, v->velocity_base, v->timbre);
            uint8_t ns = scale_sustain(nv, env->sustain_level);
            if (v->attack_target != 0u) {
                v->attack_target = nv;
                v->sustain_level = ns;
            } else if (v->held || (m->sustain_mask & sustain_bit) != 0u) {
                v->sustain_level = ns;
                if (ns != 0u || nv < v->velocity) {
                    v->velocity = nv;
                    set_gain_ramp(v);
                }
            }
        }
        update_rank(m, i);
    }
}

/* Keep the dispatcher's register saves off the incomplete-message path. */
__attribute__((noinline))
static void midi_dispatch(midi_synth_t *m, uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t ch = status & 0x0Fu;
    uint8_t cmd = status >> 4;

    if (cmd == 0x9u && d2 != 0u) {
        uint8_t dt = DRUM_T_GENERIC;
        if (ch == 9u) {
            dt = (d1 >= 35u && d1 <= 81u) ? k_drum_type_map[d1 - 35u] : DRUM_T_GENERIC;
            /* Closed or pedal hi-hat chokes any ringing open hi-hat per GM1 spec. */
            if (dt == DRUM_T_HIHAT_C) {
                uint32_t hm = m->active_mask;
                while (hm != 0u) {
                    uint32_t i = midi_ctz32(hm);
                    hm &= ~(1u << i);
                    if (m->voice[i].channel == 9u && m->voice[i].timbre == DRUM_T_HIHAT_O) {
                        m->active_mask &= ~(1u << i);
                    }
                }
            }
        }

        uint32_t slot = alloc_voice_slot(m, ch, d1);
        midi_voice_t *v = &m->voice[slot];
        v->channel = ch;
        v->note = d1;
        v->velocity_base = d2;
        v->sample_pos = 0u;
        v->phase = 0u;
        v->held = 1u;
#if defined(MIDI_COMPACT_LOG)
        v->pan = m->chan[ch].pan;
#else
        v->pan_l_q8 = pan_left_q8(m->chan[ch].pan);
        v->pan_r_q8 = pan_right_q8(m->chan[ch].pan);
#endif

        if (ch == 9u) {
            v->timbre = dt;
            if (dt == DRUM_T_SNARE) {
                v->phase_inc = DRUM_INC_SNARE;
            } else if (dt == DRUM_T_RIDE) {
                v->phase_inc = DRUM_INC_RIDE;
            } else if (dt == DRUM_T_COWBELL) {
                v->phase_inc = DRUM_INC_COWBELL;
            } else {
                v->phase_inc = calc_note_inc(d1, m->chan[9].pitch_q14);
            }
#if defined(MIDI_COMPACT_LOG)
            uint32_t vel = midi_mul_u32_u16(chan_level(&m->chan[9]), (uint32_t)d2) >> 7;
            v->velocity = (uint8_t)vel;
            v->u.drum.env = (uint16_t)(((vel + (vel << 1)) >> 2) << 8);
            v->u.drum.punch = (uint16_t)((vel >> 1) << 8);
#else
            uint32_t vel = (chan_level(&m->chan[9]) * (uint32_t)d2) >> 7;
            v->velocity = (uint8_t)vel;
            v->u.drum.env = ((vel * DRUM_BODY_GAIN) >> 7) << 16;
            v->u.drum.punch = ((vel * DRUM_PUNCH_GAIN) >> 7) << 16;
#endif
            v->decay_shift = k_drum_decay[dt];
        } else {
            uint8_t prog = m->chan[ch].program & 0x7Fu;
            /* Use pure sine above C6 (MIDI 84) so upper harmonics never alias at 24 kHz. */
            uint8_t wave_id = (d1 > 84u) ? 0u : k_gm_wave[prog];
            v->timbre = wave_id;
            v->phase_inc = calc_note_inc(d1, m->chan[ch].pitch_q14);

            uint8_t vel = melodic_velocity(m, ch, d1, d2, wave_id);
            const gm_env_t *env = &k_gm_env[prog];
            v->sustain_level = scale_sustain(vel, env->sustain_level);
            if (env->attack_shift != 0u) {
                v->attack_target = vel;
                v->velocity = 0u;
                v->decay_shift = env->attack_shift;
            } else {
                v->attack_target = 0u;
                v->velocity = vel;
                v->decay_shift = env->decay_shift;
            }
#if defined(MIDI_COMPACT_LOG)
            /* Wave phase starts at 0 (zero crossing), so instant attack needs no click ramp. */
            v->u.mel.log_gain_q4 = (uint16_t)(k_midi_vel_log[v->velocity] << 4);
            v->u.mel.log_ginc = 0;
#else
            v->u.mel.gain_q8 = 0;
            v->u.mel.gain_inc = (int32_t)v->velocity;
#endif
        }
        update_rank(m, slot);
        m->active_mask |= (1u << slot);
        return;
    }

    if (cmd == 0x8u || cmd == 0x9u) {
#if defined(MIDI_COMPACT_LOG)
        int32_t slot = find_voice_slot(m, ch, d1);
        if (slot >= 0) {
            m->voice[slot].held = 0u;
            if ((m->sustain_mask & (1u << ch)) == 0u) {
                release_voice(m, (uint32_t)slot);
            }
        }
#else
        midi_voice_t *v = find_voice(m, ch, d1);
        if (v) {
            v->held = 0u;
            if ((m->sustain_mask & (1u << ch)) == 0u) {
                release_voice(m, (uint32_t)(v - m->voice));
            }
        }
#endif
        return;
    }

    if (cmd == 0xBu) {
        switch (d1) {
        case 0x06u: /* Data Entry MSB: RPN 0,0 sets pitch bend sensitivity in semitones. */
            if (m->chan[ch].rpn_flags == 3u) {
                m->chan[ch].bend_range = (d2 > 12u) ? 12u : d2;
            }
            break;
        case 0x07u: /* Channel Volume */
            m->chan[ch].volume = d2;
            update_channel_gain(m, ch);
            break;
        case 0x0Au: { /* Pan */
            uint8_t pan = d2 & 0x7Fu;
            m->chan[ch].pan = pan;
#if !defined(MIDI_COMPACT_LOG)
            uint16_t pl = pan_left_q8(pan);
            uint16_t pr = pan_right_q8(pan);
#endif
            uint32_t mask = m->active_mask;
            while (mask != 0u) {
                uint32_t i = midi_ctz32(mask);
                mask &= ~(1u << i);
                if (m->voice[i].channel == ch) {
#if defined(MIDI_COMPACT_LOG)
                    m->voice[i].pan = pan;
#else
                    m->voice[i].pan_l_q8 = pl;
                    m->voice[i].pan_r_q8 = pr;
#endif
                }
            }
            break;
        }
        case 0x0Bu: /* Expression */
            m->chan[ch].expression = d2;
            update_channel_gain(m, ch);
            break;
        case 0x40u: /* Sustain Pedal */
            if ((d2 & 0x40u) != 0u) {
                m->sustain_mask |= (uint16_t)(1u << ch);
            } else {
                m->sustain_mask &= (uint16_t)~(1u << ch);
                uint32_t mask = m->active_mask;
                while (mask != 0u) {
                    uint32_t i = midi_ctz32(mask);
                    mask &= ~(1u << i);
                    if (m->voice[i].channel == ch && m->voice[i].held == 0u) {
                        release_voice(m, i);
                    }
                }
            }
            break;
        case 0x62u: /* NRPN LSB/MSB cancel RPN selection. */
        case 0x63u:
            m->chan[ch].rpn_flags = 0u;
            break;
        case 0x64u: /* RPN LSB */
            if (d2 == 0u) { m->chan[ch].rpn_flags |= 2u; }
            else { m->chan[ch].rpn_flags &= (uint8_t)~2u; }
            break;
        case 0x65u: /* RPN MSB */
            if (d2 == 0u) { m->chan[ch].rpn_flags |= 1u; }
            else { m->chan[ch].rpn_flags &= (uint8_t)~1u; }
            break;
        case 0x78u: { /* All Sound Off (this channel only) */
            uint32_t mask = m->active_mask;
            while (mask != 0u) {
                uint32_t i = midi_ctz32(mask);
                mask &= ~(1u << i);
                if (m->voice[i].channel == ch) {
                    m->active_mask &= ~(1u << i);
                }
            }
            m->sustain_mask &= (uint16_t)~(1u << ch);
            break;
        }
        case 0x79u: { /* Reset All Controllers on this channel only (keep program, volume, and pan). */
            reset_channel_controllers(m, ch);
            update_channel_gain(m, ch);
            uint32_t mask = m->active_mask;
            while (mask != 0u) {
                uint32_t i = midi_ctz32(mask);
                mask &= ~(1u << i);
                midi_voice_t *v = &m->voice[i];
                if (v->channel != ch) {
                    continue;
                }
                if (ch != 9u) {
                    v->phase_inc = calc_note_inc(v->note, 16384u);
                }
                if (v->held == 0u) {
                    release_voice(m, i);
                }
            }
            break;
        }
        case 0x7Bu: { /* All Notes Off (this channel only) */
            m->sustain_mask &= (uint16_t)~(1u << ch);
            uint32_t mask = m->active_mask;
            while (mask != 0u) {
                uint32_t i = midi_ctz32(mask);
                mask &= ~(1u << i);
                if (m->voice[i].channel == ch) {
                    m->voice[i].held = 0u;
                    release_voice(m, i);
                }
            }
            break;
        }
        default:
            break;
        }
        return;
    }

    if (cmd == 0xCu) {
        m->chan[ch].program = d1;
        return;
    }

    if (cmd == 0xEu) {
        uint16_t pq14 = calc_pitch_bend_q14(((uint32_t)d2 << 7) | (uint32_t)d1,
                                            m->chan[ch].bend_range);
        m->chan[ch].pitch_q14 = pq14;
        uint32_t mask = m->active_mask;
        while (mask != 0u) {
            uint32_t i = midi_ctz32(mask);
            mask &= ~(1u << i);
            midi_voice_t *v = &m->voice[i];
            if (v->channel == ch && ch != 9u) {
                v->phase_inc = calc_note_inc(v->note, pq14);
            }
        }
    }
}

static inline uint8_t chan_msg_len(uint8_t status) {
    return ((status & 0xE0u) == 0xC0u) ? 2u : 3u;
}

enum {
    SYSEX_IDLE = 0,
    SYSEX_MFR,
    SYSEX_ROLAND_DEV,
    SYSEX_UNIV_DEV,
    SYSEX_ROLAND_MODEL,
    SYSEX_UNIV_SUB1,
    SYSEX_MT32_CMD,
    SYSEX_GS_CMD,
    SYSEX_GM_SUB2,
    SYSEX_MT32_DATA
};

#ifdef SND2LPT_MT32_CHANNELS
static void mt32_detach(midi_synth_t *m, unsigned ch) {
    /* The old receive channel can no longer send pedal-up or note-off. */
    midi_dispatch(m, 0xB0u | ch, 64u, 0u);
    midi_dispatch(m, 0xB0u | ch, 120u, 0u);
}

/* MT-32 system offsets 0x0D..0x15 select the receive channels for eight parts and rhythm. */
static void mt32_assign(midi_synth_t *m) {
    const uint8_t *data = m->dt1;
    if (m->dt1_len < 5u || data[0] != 0x10u || data[1] != 0u) { return; }
    uint8_t sum = 0u;
    for (unsigned i = 0; i < m->dt1_len; ++i) { sum += data[i]; }
    if (sum & 0x7Fu) { return; }

    for (unsigned i = 3u; i + 1u < m->dt1_len; ++i) {
        unsigned offset = data[2] + i - 3u;
        if (offset < 0x0Du || offset > 0x15u || data[i] > 16u) { continue; }
        unsigned part = offset - 0x0Du;
        if (!m->assigned) {
            mt32_detach(m, 0u);
            for (unsigned ch = 10; ch < MIDI_CHANNELS; ++ch) { mt32_detach(m, ch); }
            for (unsigned j = 0; j < 9u; ++j) { m->part_channel[j] = j + 1u; }
            m->assigned = 1u;
        }
        if (m->part_channel[part] != data[i]) {
            mt32_detach(m, part + 1u);
            m->part_channel[part] = data[i];
        }
    }
}
#endif

static inline void midi_route(midi_synth_t *m, uint8_t status, uint8_t d1, uint8_t d2) {
    if ((status >> 4) == 0xCu && m->mt32_mode) { d1 = k_mt32_to_gm[d1]; }
#ifdef SND2LPT_MT32_CHANNELS
    /* Keep each program on its part. Several parts can share one receive channel. */
    if (m->assigned) {
        for (unsigned i = 0; i < 9u; ++i) {
            if (m->part_channel[i] == (status & 15u)) {
                midi_dispatch(m, (status & 0xF0u) | (i + 1u), d1, d2);
            }
        }
        return;
    }
#endif
    midi_dispatch(m, status, d1, d2);
}

/* Match Roland MT-32 (41 xx 16 12), GS (41 xx 42 12), and GM On (7E xx 09 01/03). */
__attribute__((noinline))
static void midi_sysex_byte(midi_synth_t *m, uint8_t byte) {
    uint8_t next = SYSEX_IDLE;
    int8_t target = -1;

    switch (m->sysex_state) {
    case SYSEX_MFR:
        if (byte == 0x41u) { next = SYSEX_ROLAND_DEV; }
        else if (byte == 0x7Eu) { next = SYSEX_UNIV_DEV; }
        break;
    case SYSEX_ROLAND_DEV:
        next = SYSEX_ROLAND_MODEL;
        break;
    case SYSEX_UNIV_DEV:
        next = SYSEX_UNIV_SUB1;
        break;
    case SYSEX_ROLAND_MODEL:
        if (byte == 0x16u) { next = SYSEX_MT32_CMD; }
        else if (byte == 0x42u) { next = SYSEX_GS_CMD; }
        break;
    case SYSEX_UNIV_SUB1:
        if (byte == 0x09u) { next = SYSEX_GM_SUB2; }
        break;
    case SYSEX_MT32_CMD:
        if (byte == 0x12u) { target = 1; }
        break;
    case SYSEX_GS_CMD:
        if (byte == 0x12u) { target = 0; }
        break;
    case SYSEX_GM_SUB2:
        if (byte == 0x01u || byte == 0x03u) { target = 0; }
        break;
    default:
        break;
    }

#ifdef SND2LPT_MT32_CHANNELS
    if (target == 1) {
        m->dt1_len = 0u;
        next = SYSEX_MT32_DATA;
    } else if (target == 0 && m->assigned) {
        for (unsigned i = 1u; i <= 9u; ++i) { mt32_detach(m, i); }
        m->assigned = 0u;
    } else if (m->sysex_state == SYSEX_MT32_DATA) {
        if (byte == 0xF7u) {
            mt32_assign(m);
        } else if (m->dt1_len < sizeof(m->dt1)) {
            m->dt1[m->dt1_len++] = byte;
            next = SYSEX_MT32_DATA;
        }
    }
#endif
    m->sysex_state = next;
    if (target >= 0 && m->mt32_mode != (uint8_t)target) {
        m->mt32_mode = (uint8_t)target;
        midi_set_bend_range(m, default_bend_range(m->mt32_mode));
    }
}

void midi_synth_write_byte(midi_synth_t *m, uint8_t byte) {
    if (byte < 0x80u) {
        /* SysEx and system-common status clear running status. */
        uint8_t len = m->msg_len;
        if (!len) {
            if (!m->run_status) {
                if (m->sysex_state != SYSEX_IDLE) {
                    midi_sysex_byte(m, byte);
                }
                return;
            }
            len = chan_msg_len(m->run_status);
            m->msg_len = len;
            m->msg_pos = 1;
        }
        m->msg[m->msg_pos++] = byte;
        if (m->msg_pos == len) {
            m->msg_len = 0;
            if (m->msg[0] < 0xF0u) {
                midi_route(m, m->msg[0], m->msg[1], len == 3u ? m->msg[2] : 0u);
            }
        }
        return;
    }

    /* System real-time bytes (0xF8..0xFF) never affect running status or SysEx. */
    if (byte >= 0xF8u) {
        return;
    }
    if (byte == 0xF0u) {
        m->run_status = 0u;
        m->msg_len = 0u;
        m->sysex_state = SYSEX_MFR;
        return;
    }
    if (byte == 0xF7u) {
        if (m->sysex_state == SYSEX_MT32_DATA) { midi_sysex_byte(m, byte); }
        m->sysex_state = SYSEX_IDLE;
        return;
    }
    m->sysex_state = SYSEX_IDLE;
    m->msg[0] = byte;
    m->msg_pos = 1u;
    if (byte < 0xF0u) {
        m->run_status = byte;
        m->msg_len = chan_msg_len(byte);
    } else {
        m->run_status = 0u;
        m->msg_len = (byte == 0xF2u) ? 3u : ((byte == 0xF1u || byte == 0xF3u) ? 2u : 0u);
    }
}

void midi_synth_write_cmd(midi_synth_t *m, uint8_t cmd) {
    if (cmd == 0xFFu) {
        midi_synth_reset(m);
    }
}

static inline int32_t drum_noise(midi_synth_t *m) {
    uint32_t s = m->noise_seed;
    s = (s >> 1) ^ ((0u - (s & 1u)) & 0xD0000001u);
    m->noise_seed = s;
    return (int32_t)((s >> 8) & 0xFFu) - 128;
}

static inline int32_t drum_metal(midi_synth_t *m) {
    int32_t n = drum_noise(m);
    int32_t d1 = n - (int32_t)m->metal_d1;
    int32_t hp = d1 - (int32_t)m->metal_d2;
    m->metal_d1 = (int16_t)n;
    m->metal_d2 = (int16_t)d1;
    return hp >> 1;
}

#if defined(MIDI_COMPACT_LOG)
_Static_assert(sizeof(midi_voice_t) == 24 &&
               offsetof(midi_voice_t, phase) == 12 &&
               offsetof(midi_voice_t, phase_inc) == 16 &&
               offsetof(midi_voice_t, u.mel.log_gain_q4) == 20 &&
               offsetof(midi_voice_t, u.mel.log_ginc) == 22, "MIDI compact voice layout");

#if defined(__riscv) && !defined(MIDI_REFERENCE)
extern void midi_melodic16_rv32(midi_voice_t *v, const int16_t *wave,
                                const uint16_t *exp256,
                                int32_t *acc_main, int32_t *acc_other,
                                uint32_t pan_other_log);
#else
static void midi_melodic16_log_c(midi_voice_t *v, const int16_t *wave,
                                 const uint16_t *exp256,
                                 int32_t *acc_main, int32_t *acc_other,
                                 uint32_t pan_other_log) {
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    uint32_t lg_q4 = v->u.mel.log_gain_q4;
    int32_t  lginc = v->u.mel.log_ginc;

    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        int32_t sgn = (int32_t)phase >> 31;
        uint32_t idx = phase >> 23;
        phase += pinc;
        uint32_t mi = ((idx ^ (uint32_t)sgn) - (uint32_t)sgn) & 255u;
        int32_t entry = (int32_t)wave[mi];
        int32_t esgn = entry >> 31;
        uint32_t atten = (uint32_t)(entry ^ esgn);
        int32_t fsgn = sgn ^ esgn;

        lg_q4 = (uint32_t)((int32_t)lg_q4 + lginc);
        atten += lg_q4 >> 4;

        uint32_t mag = (uint32_t)exp256[atten & 255u] >> (atten >> 8);
        acc_main[i] += (int32_t)mag ^ fsgn;
        if (acc_other != NULL) {
            uint32_t oatt = atten + pan_other_log;
            uint32_t omag = (uint32_t)exp256[oatt & 255u] >> (oatt >> 8);
            acc_other[i] += (int32_t)omag ^ fsgn;
        }
    }
    v->phase = phase;
    v->u.mel.log_gain_q4 = (uint16_t)lg_q4;
}
#endif

static inline int32_t midi_drum_sine_s8(uint32_t phase) {
    int32_t sgn = (int32_t)phase >> 31;
    uint32_t idx = phase >> 23;
    uint32_t mi = ((idx ^ (uint32_t)sgn) - (uint32_t)sgn) & 255u;
    int32_t entry = (int32_t)k_midi_waves_log[0][mi];
    int32_t esgn = entry >> 31;
    uint32_t atten = (uint32_t)(entry ^ esgn);
    int32_t fsgn = sgn ^ esgn;
    uint32_t mag = (uint32_t)k_midi_exp256[atten & 255u] >> ((atten >> 8) + 8u);
    return ((int32_t)mag ^ fsgn) - fsgn;
}

/* Render 16 percussion samples into compact int16_t raw[16], then scale/pan once (zero multiplies). */
__attribute__((noinline))
static void midi_drum_block16(midi_synth_t *m, midi_voice_t *v, uint32_t bit,
                              int32_t acc_l[MIDI_BLOCK_SAMPLES],
                              int32_t acc_r[MIDI_BLOCK_SAMPLES],
                              int32_t acc_m[MIDI_BLOCK_SAMPLES]) {
    uint32_t env   = v->u.drum.env;
    uint32_t punch = v->u.drum.punch;
    uint32_t amp   = (env + punch) >> 8;
    if (amp > 255u) { amp = 255u; }

    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    uint16_t spos  = v->sample_pos;
    int16_t  raw[MIDI_BLOCK_SAMPLES];

    switch (v->timbre) {
    case DRUM_T_KICK: {
        uint32_t kick_step = pinc >> 7;
        uint32_t kick_sweep = (spos < 512u)
            ? midi_mul_u32_u16(kick_step, 512u - (uint32_t)spos) : 0u;
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            phase += pinc + kick_sweep;
            if (kick_sweep >= kick_step) { kick_sweep -= kick_step; }
            else { kick_sweep = 0u; }
            int32_t sig = midi_drum_sine_s8(phase);
            if (spos < 64u) { sig += drum_noise(m); }
            raw[i] = (int16_t)sig;
            spos++;
        }
        break;
    }
    case DRUM_T_SNARE:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            phase += pinc;
            int32_t tone = midi_drum_sine_s8(phase);
            int32_t n = drum_noise(m);
            int32_t sum = ((n << 3) - n) + (tone + (tone << 1));
            raw[i] = (int16_t)(((sum << 4) + (sum << 3) + (sum << 1)) >> 8);
        }
        break;
    case DRUM_T_TOM:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            phase += pinc;
            raw[i] = (int16_t)(midi_drum_sine_s8(phase) + (drum_noise(m) >> 2));
        }
        break;
    case DRUM_T_HIHAT_C:
    case DRUM_T_HIHAT_O:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            raw[i] = (int16_t)drum_metal(m);
        }
        break;
    case DRUM_T_CRASH:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            raw[i] = (int16_t)(drum_metal(m) + drum_metal(m));
        }
        break;
    case DRUM_T_RIDE:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            phase += pinc;
            raw[i] = (int16_t)((midi_drum_sine_s8(phase) + drum_metal(m)) >> 1);
        }
        break;
    case DRUM_T_COWBELL:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            phase += pinc;
            raw[i] = (int16_t)midi_drum_sine_s8(phase);
        }
        break;
    default:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            raw[i] = (int16_t)drum_noise(m);
        }
        break;
    }

    /* 2-term shift-add amp (1.0x or 1.5x per octave): 2 registers, zero spills on RV32EC. */
    if (amp > 0u) {
        uint32_t sh = 0u;
        for (uint32_t t = amp; t >= 2u; t >>= 1) { sh++; }
        uint32_t base = 1u << sh;
        uint32_t rem4 = (amp - base) << 2;
        int32_t half_mask = 0;
        if (rem4 >= (base + (base << 1))) {
            sh++;
        } else if (rem4 >= base) {
            half_mask = -1;
        }

        uint8_t pan = v->pan;
        if (pan == 64u || pan == 0u || pan == 127u) {
            int32_t *dst = (pan == 64u) ? acc_m : ((pan == 0u) ? acc_l : acc_r);
            for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
                int32_t s = (int32_t)((uint32_t)(int32_t)raw[i] << sh);
                s += (s >> 1) & half_mask;
                dst[i] += s;
            }
        } else {
            int32_t *dst_main = (pan < 64u) ? acc_l : acc_r;
            int32_t *dst_other = (pan < 64u) ? acc_r : acc_l;
            uint32_t pd = (pan < 64u) ? pan : (127u - pan);
            uint32_t psh = (pd >= 32u) ? 1u : ((pd >= 16u) ? 2u : 3u);
            for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
                int32_t s = (int32_t)((uint32_t)(int32_t)raw[i] << sh);
                s += (s >> 1) & half_mask;
                dst_main[i] += s;
                dst_other[i] += s >> psh;
            }
        }
    }

    /* Step Q8 drum envelopes once per 16-sample block (equivalent to 16 single-sample steps). */
    uint32_t estep = env >> (v->decay_shift - 4u);
    env = (env > estep) ? (env - (estep ? estep : 1u)) : 0u;
    punch -= punch >> 2;

    v->phase = phase;
    v->u.drum.env = (uint16_t)env;
    v->u.drum.punch = (uint16_t)punch;
    uint16_t next_spos = (uint16_t)(v->sample_pos + MIDI_BLOCK_SAMPLES);
    v->sample_pos = (next_spos < 512u) ? next_spos : 512u;
    if (env < 256u) {
        m->active_mask &= ~bit;
    }
}
#else
#if defined(__arm__) && !defined(MIDI_REFERENCE)
_Static_assert(MIDI_BLOCK_SAMPLES == 16 &&
               sizeof(k_midi_waves[0]) == 1024, "MIDI block and wave layout");
_Static_assert(offsetof(midi_voice_t, pan_l_q8) == 8 && offsetof(midi_voice_t, pan_r_q8) == 10 &&
               offsetof(midi_voice_t, phase) == 16 && offsetof(midi_voice_t, phase_inc) == 20 &&
               offsetof(midi_voice_t, u.mel.gain_q8) == 24 &&
               offsetof(midi_voice_t, u.mel.gain_inc) == 28, "MIDI voice layout");
extern void midi_melodic16_m0(midi_voice_t *v, const int16_t *wave, int32_t *left, int32_t *right);
#else
/* Render 16 samples of one centered melodic voice into mono buffer (leaf .ramfunc). */
__attribute__((section(".ramfunc"), noinline))
static void midi_melodic_center16(midi_voice_t *v, int32_t acc[MIDI_BLOCK_SAMPLES]) {
    const int16_t *wave = k_midi_waves[v->timbre];
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    int32_t  gain  = v->u.mel.gain_q8;
    int32_t  ginc  = v->u.mel.gain_inc;

    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        int32_t sv = (int32_t)wave[phase >> 23];
        phase += pinc;
        gain += ginc;
        acc[i] += (gain * sv) >> 16;
    }

    v->phase = phase;
    v->u.mel.gain_q8 = gain;
}

/* Render 16 samples of one panned melodic voice into stereo buffers (leaf .ramfunc). */
__attribute__((section(".ramfunc"), noinline))
static void midi_melodic_pan16(midi_voice_t *v,
                               int32_t acc_l[MIDI_BLOCK_SAMPLES],
                               int32_t acc_r[MIDI_BLOCK_SAMPLES]) {
    const int16_t *wave = k_midi_waves[v->timbre];
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    int32_t  gain  = v->u.mel.gain_q8;
    int32_t  ginc  = v->u.mel.gain_inc;
    int32_t  pl    = (int32_t)v->pan_l_q8;
    int32_t  pr    = (int32_t)v->pan_r_q8;

    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        int32_t sv = (int32_t)wave[phase >> 23];
        phase += pinc;
        gain += ginc;
        int32_t s = (gain * sv) >> 16;
        acc_l[i] += (s * pl) >> 8;
        acc_r[i] += (s * pr) >> 8;
    }

    v->phase = phase;
    v->u.mel.gain_q8 = gain;
}
#endif

/* Render 16 samples of one percussion voice in Flash so drum switch runs once per block. */
__attribute__((noinline))
static void midi_drum_block16(midi_synth_t *m, midi_voice_t *v, uint32_t bit,
                              int32_t acc_l[MIDI_BLOCK_SAMPLES],
                              int32_t acc_r[MIDI_BLOCK_SAMPLES],
                              int32_t acc_m[MIDI_BLOCK_SAMPLES]) {
    const int16_t *sine = k_midi_waves[0];
    uint32_t env   = v->u.drum.env;
    uint32_t punch = v->u.drum.punch;
    uint8_t  dsh   = v->decay_shift;
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    uint16_t spos  = v->sample_pos;
    int32_t  pl    = (int32_t)v->pan_l_q8;
    int32_t  pr    = (int32_t)v->pan_r_q8;
    uint32_t centered = (pl == 256 && pr == 256);

    int32_t tmp[MIDI_BLOCK_SAMPLES];

    switch (v->timbre) {
    case DRUM_T_KICK:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            uint32_t inc = pinc;
            if (spos < 512u) {
                inc += (pinc >> 7) * (uint32_t)(512u - spos);
            }
            phase += inc;
            int32_t s = amp * ((int32_t)sine[phase >> 23] >> 8);
            if (spos < 64u) {
                s += amp * drum_noise(m);
            }
            tmp[i] = s;
            env -= env >> dsh;
            punch -= punch >> 6;
            spos++;
        }
        break;
    case DRUM_T_SNARE:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            int32_t tone = (int32_t)sine[phase >> 23] >> 8;
            int32_t mix = ((drum_noise(m) * 7 + tone * 3) * 26) >> 8;
            tmp[i] = amp * mix;
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_TOM:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            int32_t tone = (int32_t)sine[phase >> 23] >> 8;
            tmp[i] = amp * (tone + (drum_noise(m) >> 2));
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_HIHAT_C:
    case DRUM_T_HIHAT_O:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            tmp[i] = amp * drum_metal(m);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_CRASH:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            tmp[i] = amp * (drum_metal(m) + drum_metal(m));
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_RIDE:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            int32_t ping = (int32_t)sine[phase >> 23] >> 8;
            tmp[i] = amp * ((ping + drum_metal(m)) >> 1);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_COWBELL:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            tmp[i] = amp * ((int32_t)sine[phase >> 23] >> 8);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    default:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            tmp[i] = amp * drum_noise(m);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    }

    if (centered) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            acc_m[i] += tmp[i];
        }
    } else {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            acc_l[i] += (tmp[i] * pl) >> 8;
            acc_r[i] += (tmp[i] * pr) >> 8;
        }
    }

    v->phase = phase;
    v->u.drum.env = env;
    v->u.drum.punch = punch;
    v->sample_pos = (uint16_t)(v->sample_pos + MIDI_BLOCK_SAMPLES);
    if (env < (1u << 16)) {
        m->active_mask &= ~bit;
    }
}
#endif

static inline void midi_zero16(int32_t buf[MIDI_BLOCK_SAMPLES]) {
    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        buf[i] = 0;
    }
}

void midi_synth_render16(midi_synth_t *m,
                         int16_t out_l[MIDI_BLOCK_SAMPLES],
                         int16_t out_r[MIDI_BLOCK_SAMPLES]) {
    uint32_t active = m->active_mask;
    if (active == 0u) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            out_l[i] = 0;
            out_r[i] = 0;
        }
        return;
    }

    int32_t acc_l[MIDI_BLOCK_SAMPLES];
    int32_t acc_r[MIDI_BLOCK_SAMPLES];
    int32_t acc_m[MIDI_BLOCK_SAMPLES];
    uint32_t used = 0u; /* bit 0: mono acc_m, bit 1: stereo acc_l/acc_r */

#if defined(MIDI_COMPACT_LOG)
    /* Bit-shift scan avoids 24-byte index multiply and CTZ calls when many voices are active. */
    uint32_t bit = 1u;
    midi_voice_t *v = m->voice;
    while (active != 0u) {
        if ((active & 0xFFu) == 0u) {
            active >>= 8;
            bit <<= 8;
            v += 8;
            continue;
        }
        uint32_t hit = active & 1u;
        active >>= 1;
        if (!hit) {
            bit <<= 1;
            v++;
            continue;
        }
#else
    do {
        uint32_t idx = midi_ctz32(active);
        uint32_t bit = 1u << idx;
        active ^= bit;

        midi_voice_t *v = &m->voice[idx];
#endif
        if (v->channel == 9u) {
#if defined(MIDI_COMPACT_LOG)
            uint32_t center = (v->pan == 64u);
#else
            uint32_t center = v->pan_l_q8 == 256u && v->pan_r_q8 == 256u;
#endif
            if (center) {
                if ((used & 1u) == 0u) { midi_zero16(acc_m); used |= 1u; }
            } else if ((used & 2u) == 0u) {
                midi_zero16(acc_l); midi_zero16(acc_r); used |= 2u;
            }
            midi_drum_block16(m, v, bit, acc_l, acc_r, acc_m);
#if defined(MIDI_COMPACT_LOG)
            bit <<= 1;
            v++;
#endif
            continue;
        }

        uint16_t spos = v->sample_pos;
        if ((spos & 255u) == 0u && spos > 0u) {
            if (v->attack_target != 0u) {
                v->velocity = (uint8_t)(v->velocity + (((uint32_t)(v->attack_target - v->velocity) >> v->decay_shift) | 1u));
                if (v->velocity >= v->attack_target) {
                    v->velocity = v->attack_target;
                    v->attack_target = 0u;
                    v->decay_shift = k_gm_env[m->chan[v->channel].program & 0x7Fu].decay_shift;
                }
            } else if (v->velocity > v->sustain_level) {
                v->velocity = (uint8_t)(v->velocity - (((uint32_t)(v->velocity - v->sustain_level) >> v->decay_shift) | 1u));
            }
            set_gain_ramp(v);
#if defined(MIDI_COMPACT_LOG)
            if (v->velocity == 0u && v->u.mel.log_gain_q4 >= (uint16_t)((MIDI_LOG_MUTE - 8u) << 4)) {
#else
            update_rank(m, idx);
            if (v->velocity == 0u && v->u.mel.gain_q8 < 256) {
#endif
                uint8_t sustained = (v->held != 0u || (m->sustain_mask & (1u << v->channel)) != 0u) &&
                                    (k_gm_env[m->chan[v->channel].program & 0x7Fu].sustain_level != 0u);
                if (!sustained) {
                    m->active_mask &= ~bit;
#if defined(MIDI_COMPACT_LOG)
                    bit <<= 1;
                    v++;
#endif
                    continue;
                }
            }
        }
#if defined(MIDI_COMPACT_LOG)
        uint16_t next_spos = (uint16_t)(spos + MIDI_BLOCK_SAMPLES);
        v->sample_pos = (next_spos == 0u) ? 256u : next_spos;

        uint8_t pan = v->pan;
        int32_t *acc_main;
        int32_t *acc_other = NULL;
        uint32_t pan_other_log = 0u;
        if (pan == 64u) {
            if ((used & 1u) == 0u) { midi_zero16(acc_m); used |= 1u; }
            acc_main = acc_m;
        } else {
            if ((used & 2u) == 0u) { midi_zero16(acc_l); midi_zero16(acc_r); used |= 2u; }
            if (pan == 0u) {
                acc_main = acc_l;
            } else if (pan == 127u) {
                acc_main = acc_r;
            } else if (pan < 64u) {
                acc_main = acc_l;
                acc_other = acc_r;
                pan_other_log = k_midi_vel_log[(uint32_t)pan << 2];
            } else {
                acc_main = acc_r;
                acc_other = acc_l;
                pan_other_log = k_midi_vel_log[(uint32_t)(127u - pan) << 2];
            }
        }
#if defined(__riscv) && !defined(MIDI_REFERENCE)
        midi_melodic16_rv32(v, k_midi_waves_log[v->timbre], k_midi_exp256,
                            acc_main, acc_other, pan_other_log);
#else
        midi_melodic16_log_c(v, k_midi_waves_log[v->timbre], k_midi_exp256,
                             acc_main, acc_other, pan_other_log);
#endif
#else
        v->sample_pos = (uint16_t)(spos + MIDI_BLOCK_SAMPLES);

        if (v->pan_l_q8 == 256u && v->pan_r_q8 == 256u) {
            if ((used & 1u) == 0u) { midi_zero16(acc_m); used |= 1u; }
#if defined(__arm__) && !defined(MIDI_REFERENCE)
            midi_melodic16_m0(v, k_midi_waves[v->timbre], acc_m, NULL);
#else
            midi_melodic_center16(v, acc_m);
#endif
        } else {
            if ((used & 2u) == 0u) { midi_zero16(acc_l); midi_zero16(acc_r); used |= 2u; }
#if defined(__arm__) && !defined(MIDI_REFERENCE)
            midi_melodic16_m0(v, k_midi_waves[v->timbre], acc_l, acc_r);
#else
            midi_melodic_pan16(v, acc_l, acc_r);
#endif
        }
#endif
#if defined(MIDI_COMPACT_LOG)
        bit <<= 1;
        v++;
    }
#else
    } while (active != 0u);
#endif

    if (used == 3u) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t mono = acc_m[i];
            out_l[i] = midi_sat_s16((acc_l[i] + mono) >> 2);
            out_r[i] = midi_sat_s16((acc_r[i] + mono) >> 2);
        }
    } else if (used == 2u) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            out_l[i] = midi_sat_s16(acc_l[i] >> 2);
            out_r[i] = midi_sat_s16(acc_r[i] >> 2);
        }
    } else if (used == 1u) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int16_t s = midi_sat_s16(acc_m[i] >> 2);
            out_l[i] = s;
            out_r[i] = s;
        }
    } else {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            out_l[i] = 0;
            out_r[i] = 0;
        }
    }
}

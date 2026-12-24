/* Compare optimized and reference paths on the same emulated Cortex-M0. */
#include <stddef.h>
#include "ay_synth.h"
#include "square_synth.h"
#include "midi_synth.h"
#include "opl2_fast.h"

void ref_ay(ay_synth_t *, int16_t *, int16_t *);
void ref_cms(cms_synth_t *, int16_t *, int16_t *);

void *memset(void *dst, int value, size_t count) {
    unsigned char *p = dst;
    while (count--) *p++ = (unsigned char)value;
    return dst;
}

static int equal(const void *a, const void *b, size_t count) {
    const unsigned char *x = a, *y = b;
    while (count--) {
        if (*x++ != *y++) return 0;
    }
    return 1;
}

static uint32_t state;

static uint16_t next_value(void) {
    state = state * 1664525u + 1013904223u;
    return (uint16_t)(state >> 16);
}

static void ay_write(ay_synth_t *s, unsigned chip, unsigned reg, unsigned val) {
    ay_synth_write(s, chip, 0, reg);
    ay_synth_write(s, chip, 1, val);
}

static void cms_write(cms_synth_t *s, unsigned chip, unsigned reg, unsigned val) {
    cms_synth_write(s, chip, 1, reg);
    cms_synth_write(s, chip, 0, val);
}

unsigned check_ay(unsigned seed, unsigned frames) {
    static const uint16_t periods[] = {0,1,2,3,7,111,112,113,127,128,255,256,65535};
    ay_synth_t a, b;
    state = seed;
    ay_synth_reset(&a);
    ay_synth_reset(&b);
    for (unsigned i = 0; i < frames; ++i) {
        unsigned c = next_value() & 1u;
        if (i % 43 == 0) {
            unsigned shape = next_value() & 15u;
            shape |= (9u + next_value() % 3u) << 4;
            ay_write(&a, c, 13, shape);
            ay_write(&b, c, 13, shape);
        }
        if (i % 7 == 0) {
            unsigned reg = next_value() & 15u;
            unsigned value = next_value();
            ay_write(&a, c, reg, value);
            ay_write(&b, c, reg, value);
        }
        if (i % 307 == 0) {
            /* A large old counter and small new period exercise the division fallback. */
            ay_write(&a, c, 13, 0xA0);
            ay_write(&b, c, 13, 0xA0);
            for (unsigned j = 0; j < 3; ++j) {
                unsigned period = periods[next_value() % (sizeof(periods) / sizeof(periods[0]))];
                a.chip[c].tone[j].count = b.chip[c].tone[j].count = next_value();
                ay_write(&a, c, 2 * j, period);
                ay_write(&b, c, 2 * j, period);
                ay_write(&a, c, 2 * j + 1, period >> 8);
                ay_write(&b, c, 2 * j + 1, period >> 8);
            }
        }
        int16_t l, r, x, y;
        ref_ay(&a, &l, &r);
        ay_synth_sample(&b, &x, &y);
        if (l != x || r != y || !equal(&a, &b, sizeof(a))) return i + 1;
    }
    return 0;
}

unsigned check_cms(unsigned seed, unsigned frames) {
    cms_synth_t a = {0}, b = {0};
    state = seed;
    cms_synth_reset(&a);
    cms_synth_reset(&b);
    for (unsigned i = 0; i < frames; ++i) {
        if (i % 257 == 0) {
            for (unsigned c = 0; c < 2; ++c) {
                cms_write(&a, c, 28, 1);
                cms_write(&b, c, 28, 1);
                for (unsigned reg = 24; reg <= 25; ++reg) {
                    unsigned type = 128u | (next_value() & 31u);
                    cms_write(&a, c, reg, type);
                    cms_write(&b, c, reg, type);
                }
            }
        }
        unsigned c = next_value() & 1u;
        unsigned reg = next_value() & 31u;
        unsigned val = next_value();
        cms_write(&a, c, reg, val);
        cms_write(&b, c, reg, val);
        int16_t l, r, x, y;
        ref_cms(&a, &l, &r);
        cms_synth_sample(&b, &x, &y);
        if (l != x || r != y || !equal(&a, &b, sizeof(a))) return i + 1;
    }
    return 0;
}

void ref_midi_write(midi_synth_t *, uint8_t);
void ref_midi(midi_synth_t *, int16_t *, int16_t *);
void ref_opl2(opl2_fast_t *, uint8_t, uint8_t);

static void midi_pair(midi_synth_t *a, midi_synth_t *b, uint8_t byte) {
    ref_midi_write(a, byte);
    midi_synth_write_byte(b, byte);
}

unsigned check_midi(unsigned seed, unsigned blocks) {
    midi_synth_t a, b;
    state = seed;
    midi_synth_reset(&a);
    midi_synth_reset(&b);
    /* Fill all slots, then alternate between a retrigger and a new key. */
    for (unsigned i = 0; i < 64; ++i) {
        midi_pair(&a, &b, 0x90);
        midi_pair(&a, &b, i < 24 ? 48 + i : ((i & 1u) ? 60 : i));
        midi_pair(&a, &b, 100);
        if (!equal(&a, &b, sizeof(a))) return i + 1;
    }
    for (unsigned i = 0; i < blocks; ++i) {
        unsigned ch = i % 16;
        unsigned pan = (i / 16) % 128;
        midi_pair(&a, &b, 0xB0 | ch);
        midi_pair(&a, &b, 10);
        midi_pair(&a, &b, pan);
        if (i % 3 == 0) {
            static const uint8_t controllers[] = {7, 11, 64, 120, 121, 123};
            midi_pair(&a, &b, controllers[next_value() % sizeof(controllers)]);
            midi_pair(&a, &b, next_value() & 127);
        }
        if (i % 5 == 0) {
            midi_pair(&a, &b, 0xC0 | ch);
            midi_pair(&a, &b, next_value() & 127);
        }
        /* Include releases, retriggers and inactive slots with stale keys. */
        midi_pair(&a, &b, (i % 7 ? 0x90 : 0x80) | ch);
        midi_pair(&a, &b, 36 + next_value() % 48);
        midi_pair(&a, &b, next_value() & 127);
        int16_t l[16], r[16], x[16], y[16];
        ref_midi(&a, l, r);
        midi_synth_render16(&b, x, y);
        if (!equal(l, x, sizeof(l)) || !equal(r, y, sizeof(r)) ||
            !equal(&a, &b, sizeof(a))) return i + 1;
    }
    return 0;
}

unsigned check_opl2(unsigned seed, unsigned blocks) {
    opl2_fast_t a, b;
    state = seed;
    opl2_fast_reset(&a);
    opl2_fast_reset(&b);
    for (unsigned i = 0; i < blocks; ++i) {
        unsigned ch = i % 9;
        /* Both chips use the same waveform pointers. Only the pitch refresh differs. */
        uint8_t regs[] = {next_value() % 0xE0u, 0xB0u + ch, 0xA0u + ch, 8, 0xA0u + ch};
        uint8_t low = next_value();
        for (unsigned j = 0; j < sizeof(regs); ++j) {
            uint8_t value = j == 2 || j == 4 ? low : next_value();
            ref_opl2(&a, regs[j], value);
            opl2_fast_write(&b, regs[j], value);
            if (!equal(&a, &b, sizeof(a))) return i + 1;
        }
        int16_t x[16], y[16];
        opl2_fast_render16(&a, x);
        opl2_fast_render16(&b, y);
        if (!equal(x, y, sizeof(x)) || !equal(&a, &b, sizeof(a))) return i + 1;
    }
    return 0;
}

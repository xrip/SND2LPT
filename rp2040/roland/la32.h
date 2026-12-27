/* SPDX-License-Identifier: LGPL-2.1-or-later
 * SND2LPT LA32 port based on Munt. See NOTICE.md. */
#ifndef SND2LPT_LA32_H
#define SND2LPT_LA32_H

#include <stddef.h>
#include <stdint.h>

enum { LA_BLOCK = 32 };

/* A run ends before the next pitch tick, ramp target or envelope interrupt.
 * Linear controls start at the first sample. Only oscillator state carries over. */
typedef struct {
    uint32_t position;
    uint32_t step;
    int32_t attenuation, attenuation_step;
    int32_t cutoff, cutoff_step;
    union {
        struct {
            uint32_t factor, first_half;
            uint32_t width, resonance, decay, saw;
        } synth;
        struct {
            uint32_t limit, loop, interpolate;
        } pcm;
    };
} LaOsc;

_Static_assert(offsetof(LaOsc, attenuation) == 8 && offsetof(LaOsc, cutoff) == 16 &&
               offsetof(LaOsc, synth.factor) == 24 && offsetof(LaOsc, synth.saw) == 44 &&
               offsetof(LaOsc, pcm.interpolate) == 32, "Thumb oscillator layout");

/* Runs have at least one frame. PCM sources start on a word boundary and contain
 * an even number of samples. The return value excludes the end of the wave. */
unsigned la_pcm_run(LaOsc *osc, int16_t *dst, unsigned count, const uint16_t *source);
void la_synth_run(LaOsc *osc, int16_t *dst, unsigned count);
void la_ring(int16_t *master, const int16_t *slave, unsigned count, unsigned mixed);
/* Mono starts on a word boundary. The stereo bus holds offset binary with zero at 0x8000. */
void la_mix(int16_t *stereo, const int16_t *mono, uint32_t pan, unsigned count);
void la_allpass(int16_t *link, int16_t *delay, unsigned count);

typedef struct {
    int16_t *line;
    const int16_t *left, *right;
    int32_t last;
    uint32_t factor, feedback, stage;
} LaComb;

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(offsetof(LaComb, stage) == 24, "Thumb comb layout");
#endif
int la_comb(const LaComb *filter, const int16_t *link, int32_t *sum, unsigned count);

#endif

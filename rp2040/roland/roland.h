/* SPDX-License-Identifier: LGPL-2.1-or-later
 * SND2LPT LA32 port based on Munt. See NOTICE.md. */
#ifndef SND2LPT_ROLAND_H
#define SND2LPT_ROLAND_H

#include <stdbool.h>
#include "bank.h"
#include "la32.h"

enum { LA_NONE = 255 };
enum { KEY_DOWN, PEDAL, RELEASING, STEALING };
enum { LA_ADD, LA_RING_MIXED, LA_RING_ONLY, LA_SPLIT };

typedef struct {
    uint32_t remaining;
    int32_t value, delta;
    uint8_t target, phase;
    int8_t key_time;
} LaRamp;

typedef struct {
    uint32_t ticks, jitter;
    int32_t offset, target;
    int16_t change, lfo;
    uint16_t base, pitch, tick_step, finish;
    uint8_t phase, count, shifts;
    int8_t key_time;
} LaPitch;

typedef struct {
    LaOsc osc;
    LaRamp amp, filter;
    LaPitch freq;
    const LaParam *param;
    const uint16_t *pcm;
    const LaRhythm *drum;
    uint32_t pan, level_version;
    int32_t base_cutoff;
    int16_t bias;
    uint8_t filter_depth, part, note, key, velocity, sustain;
    uint8_t pair, mix, slave, wet, ended; /* One-based frame of deactivation, or zero. */
    uint8_t level, fixed_pitch;
} LaVoice;

typedef struct {
    uint32_t mask;
    uint8_t key, sustain, state, next;
} LaNote;

typedef struct {
    int32_t bend;
    uint16_t rpn;
    uint8_t expression, modulation, pedal, first, count;
} LaPart;

typedef struct {
    const LaBank *bank;
    LaSlot memory[64];
    LaPatch patches[128];
    LaTemp temp[LA_PARTS];
    LaRhythm rhythm[LA_KEYS];
    LaTimbre tones[LA_DRUMS];
    LaSystem system;
    LaPart part[LA_PARTS];
    LaVoice voice[LA_PARTIALS];
    LaNote note[LA_PARTIALS];
    uint32_t jobs, heavy, level_version;
    int32_t tune;
    uint8_t free_slot[LA_PARTIALS], free_count;
    uint16_t pending;
    uint8_t model, aborting, pending_key, pending_velocity, event;
} LaEngine;

extern LaEngine la;
extern const uint8_t la_bit_index[32];

/* For a nonzero mask this de Bruijn lookup avoids a library call on ARMv6-M. */
static inline unsigned la_first(uint32_t mask) {
    return la_bit_index[((mask & (0u - mask)) * 0x077CB531u) >> 27];
}

/* The pitch timer changes period on each tick, including the last tick of a ring pair. */
static inline unsigned la_pitch_period(uint32_t *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return 8u + (*seed >> 30);
}

static inline int la_clamp(int value, int min, int max) {
    return value < min ? min : value > max ? max : value;
}

static inline int16_t la_clip(int value) {
    return (int16_t)la_clamp(value, -32768, 32767);
}

static inline int16_t la_unbias(int16_t sample) {
    return la_clip(2 * (int16_t)(sample ^ 0x8000));
}

void la_reset(unsigned model);
bool la_ready(void);
void la_midi(uint8_t byte);
void la_render(int16_t *stereo, unsigned frames);

void la_voice_start(LaVoice *v, const LaWave *wave);
void la_voice_release(LaVoice *v, bool abort);
unsigned la_voice_output(LaVoice *v, int16_t *dst, unsigned frames);
void la_commit(unsigned index);
void la_retry(void);
void la_set_timbre(unsigned part);
void la_reset_part(unsigned part);
void la_parser_reset(void);
void la_message(unsigned status, unsigned a, unsigned b);
void la_reverb_reset(void);
void la_reverb_output(int16_t *dry, const int16_t *send, int16_t *dst, unsigned frames);
void la_reverb_comb_worker(unsigned frames);

enum { LA_MIX_TAIL = 0 }; /* 1..LA_BLOCK = generate pool, >LA_BLOCK = reverb comb + frames. */
void la_worker_launch(void);
void la_worker_start(uint32_t arg, unsigned mode);
void la_worker_wait(void);
void la_generate_pool(uint32_t heavy, unsigned frames);
void la_mix_tail(uint32_t jobs);

#if PICO_ON_DEVICE
#include "hardware/sync.h"
extern spin_lock_t *la_work_spinlock;
static inline void la_work_lock(void) { spin_lock_unsafe_blocking(la_work_spinlock); }
static inline void la_work_unlock(void) { spin_unlock_unsafe(la_work_spinlock); }
#ifndef LA_SRAM_BENCH
#define LA_XIP_STREAM 1
enum { LA_PCM_DMA = 4 };
extern bool la_pcm_active;
void la_pcm_cache_reset(void);
const uint16_t *la_pcm_cache_acquire(const uint16_t *flash, unsigned bytes);
void la_pcm_cache_bind(void);
void la_pcm_cache_kick(void);
#endif
#else
static inline void la_work_lock(void) {}
static inline void la_work_unlock(void) {}
#endif

#endif

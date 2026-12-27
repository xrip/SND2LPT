/* SPDX-License-Identifier: LGPL-2.1-or-later
 * SND2LPT LA32 port. Parameter layout based on Munt. See NOTICE.md. */
#ifndef SND2LPT_LA_BANK_H
#define SND2LPT_LA_BANK_H

#include <stdint.h>

enum { LA_MT32, LA_CM32L, LA_MODELS };
enum { LA_PARTS = 9, LA_DRUMS = 8, LA_KEYS = 85, LA_PARTIALS = 32, LA_RATE = 32000 };

/* The editable structures keep Roland's byte offsets for DT1 writes. */
typedef struct {
    uint8_t coarse, fine, follow, bend, waveform, pcm, width, velocity;
} LaWG;

typedef struct {
    uint8_t depth, velocity, follow, time[4], level[5];
} LaPitchEnv;

typedef struct {
    uint8_t cutoff, resonance, follow, bias_point, bias_level;
    uint8_t depth, velocity, depth_follow, time_follow, time[5], level[4];
} LaTVF;

typedef struct {
    uint8_t level, velocity, point1, bias1, point2, bias2, follow, time_velocity;
    uint8_t time[5], env[4];
} LaTVA;

typedef struct {
    LaWG wg;
    LaPitchEnv pitch;
    uint8_t lfo_rate, lfo_depth, lfo_mod;
    LaTVF tvf;
    LaTVA tva;
} LaParam;

typedef struct {
    uint8_t name[10], structure[2], mask, one_shot;
    LaParam partial[4];
} LaTimbre;

typedef struct {
    LaTimbre timbre;
    uint8_t padding[10];
} LaSlot;

typedef struct {
    uint8_t group, number, shift, fine, bend, assign, reverb, pad;
} LaPatch;

typedef struct {
    LaPatch patch;
    uint8_t volume, pan, pad[6];
} LaTemp;

typedef struct {
    uint8_t instrument, volume, pan, reverb;
} LaRhythm;

typedef struct {
    uint8_t tune, mode, time, level, reserve[LA_PARTS], channel[LA_PARTS], volume;
} LaSystem;

typedef struct {
    uint32_t offset;
    uint16_t pitch;
    uint8_t length_shift, flags;
} LaWave;

typedef struct {
    uint8_t patch_max[16], rhythm_max[4], system_max[23], timbre_max[72];
    uint8_t program[8], pan[9], reserve[9], pad[3];
    LaRhythm rhythm[LA_KEYS];
    LaWave wave[256];
    LaSlot factory[192]; /* Banks A, B and rhythm. Bank M is writable SRAM. */
} LaBank;

_Static_assert(sizeof(LaParam) == 58 && sizeof(LaTimbre) == 246, "Roland timbre layout");
_Static_assert(sizeof(LaTemp) == 16 && sizeof(LaSystem) == 23, "Roland system layout");
_Static_assert(sizeof(LaBank) == 51684, "pack.py layout");

extern const LaBank la_banks[LA_MODELS];
#define LA_BANK_TAG 0x3233414Cu
extern const uint32_t la_bank_tag;
extern const uint16_t la_pcm[524288];
extern const uint16_t la_exp[4096], la_sin[1024];
extern const uint32_t la_ramp_step[128];
extern const uint8_t la_level[101], la_time[256], la_master[101], la_width[101];

#endif

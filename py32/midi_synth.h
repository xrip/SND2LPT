/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_MIDI_SYNTH_H
#define SND2LPT_MIDI_SYNTH_H

#include <stdint.h>

#define MIDI_MAX_VOICES    24u
#define MIDI_CHANNELS      16u
#define MIDI_BLOCK_SAMPLES 16u

#ifdef SND2LPT_MIDI_GM
typedef struct {
    uint8_t bank_ready;
} midi_synth_t;
#else
typedef struct {
    uint8_t  channel;
    uint8_t  note;
    uint8_t  velocity;
    uint8_t  velocity_base;
    uint8_t  decay_shift;
    uint8_t  sustain_level;
    uint8_t  attack_target;
    uint8_t  timbre;     /* wave_id (0..5) for melodic, drum_type for channel 9 */
#if defined(MIDI_COMPACT_LOG)
    uint8_t  pan;        /* MIDI pan (0..127, 64 = center) */
    uint8_t  held;       /* 1 while key is down (for CC 64 sustain pedal) */
    uint16_t sample_pos;
    uint32_t phase;
    uint32_t phase_inc;
    union {
        struct {
            uint16_t log_gain_q4;
            int16_t  log_ginc;
        } mel;
        struct {
            uint16_t env;
            uint16_t punch;
        } drum;
    } u;
#else
    uint16_t pan_l_q8;
    uint16_t pan_r_q8;
    uint16_t sample_pos;
    uint8_t  held;       /* 1 while key is down (for CC 64 sustain pedal) */
    uint8_t  _pad;
    uint32_t phase;
    uint32_t phase_inc;
    union {
        struct {
            int32_t gain_q8;
            int32_t gain_inc;
        } mel;
        struct {
            uint32_t env;
            uint32_t punch;
        } drum;
    } u;
#endif
} midi_voice_t;

typedef struct {
    uint16_t pitch_q14;
    uint8_t  program;
    uint8_t  volume;
    uint8_t  expression;
    uint8_t  pan;
    uint8_t  bend_range; /* semitones (GM default 2, set via RPN 0,0) */
    uint8_t  rpn_flags;  /* bit 0: RPN MSB==0, bit 1: RPN LSB==0 */
} midi_channel_t;

typedef struct {
    midi_voice_t   voice[MIDI_MAX_VOICES];
    midi_channel_t chan[MIDI_CHANNELS];
    uint32_t active_mask;
    uint32_t noise_seed;
    uint16_t sustain_mask;
    int16_t  metal_d1;
    int16_t  metal_d2;
    uint8_t  run_status;
    uint8_t  msg[3];
    uint8_t  msg_pos;
    uint8_t  msg_len;
    uint8_t  sysex_state;
    uint8_t  mt32_mode;
#ifndef MIDI_COMPACT_LOG
    uint32_t rank_key[MIDI_MAX_VOICES];
#endif
#ifdef SND2LPT_MT32_CHANNELS
    uint8_t part_channel[9];
    uint8_t assigned;
    uint8_t dt1_len;
    uint8_t dt1[27]; /* Three address bytes, 23 system parameters and a checksum. */
#endif
} midi_synth_t;
#endif

void midi_synth_reset(midi_synth_t *m);
void midi_synth_write_byte(midi_synth_t *m, uint8_t byte);
void midi_synth_write_cmd(midi_synth_t *m, uint8_t cmd);
void midi_synth_render16(midi_synth_t *m,
                         int16_t out_l[MIDI_BLOCK_SAMPLES],
                         int16_t out_r[MIDI_BLOCK_SAMPLES]);

#endif /* SND2LPT_MIDI_SYNTH_H */

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stdbool.h>
#include "midi_synth.h"
#include "gm_bank.h"

#define INLINE static inline
#define WT_MAX_VOICES ((int)MIDI_MAX_VOICES)
#define WT_NO_WAVE_CACHE
#define MIDI_SYNTH_MT32
#include "wavetable.c.inl"

extern const uint8_t gm_bank_blob[];

bool gm_bank_ready(void) {
    gm_bank_view_t view;
    return gm_bank_view(gm_bank_blob, &view) && view.header->output_rate == SOUND_FREQUENCY;
}

void midi_synth_reset(midi_synth_t *m) {
    wt_set_bank(gm_bank_blob);
    /* DOS updates the application alone. BOOTSEL installs the sample bank. */
    m->bank_ready = gm_bank_ready();
}

void midi_synth_write_byte(midi_synth_t *m, uint8_t byte) {
    if (m->bank_ready) midi_write_byte(byte);
}

void midi_synth_write_cmd(midi_synth_t *m, uint8_t cmd) {
    if (cmd == 0xFFu) midi_synth_reset(m);
}

void midi_synth_render16(midi_synth_t *m, int16_t left[MIDI_BLOCK_SAMPLES], int16_t right[MIDI_BLOCK_SAMPLES]) {
    (void)m;
    for (unsigned i = 0; i < MIDI_BLOCK_SAMPLES; ++i) {
        midi_sample_stereo(&left[i], &right[i]);
    }
}

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "rp2040_hal.h"
#include "roland.h"

static uint16_t tail;

static void reset(unsigned model) {
    lpt_route_status(VOX_DEV_MIDI);
    tail = midi_head();
    if (la_bank_tag == LA_BANK_TAG) la_reset(model);
    audio_reset();
}

int main(void) {
    la_worker_launch();
    vox_hal_init();
    reset(LA_CM32L);
    for (;;) {
        switch (lpt_poll_mode(VOX_DEV_MIDI)) {
        case VOX_DEV_MT32:  reset(LA_MT32); break;
        case VOX_DEV_CM32L: reset(LA_CM32L); break;
        case VOX_DEV_MIDI:  reset(la.model); break;
        }
        if (!la.bank) continue; /* A DOS-only update can precede the first UF2 bank install. */
        uint16_t available = midi_head() - tail;
        if (available >= MIDI_CAPACITY) {
            tail = midi_head();
            /* The lost bytes can include Note Off and pedal release. */
            la_parser_reset();
            la.pending = 0;
            for (unsigned p = 0; p < LA_PARTS; ++p) la_reset_part(p);
            continue;
        }
        bool audio_due = audio_space() >= LA_BLOCK * ROLAND_REPEAT;
        unsigned limit = audio_due ? 4u : 32u;
        for (unsigned n = 0; n < limit && n < available && la_ready(); ++n) {
            unsigned word = midi_fifo[tail++ & (MIDI_CAPACITY - 1u)];
            if ((word & (LPT_AUTOFEED | LPT_SELIN)) != (LPT_AUTOFEED | LPT_SELIN)) continue;
            if (!(word & LPT_STROBE)) la_midi(word);
            else if ((uint8_t)word == 0xFFu) la_reset(la.model);
        }
        if (!audio_due) continue;
        int16_t stereo[LA_BLOCK * 2];
        la_render(stereo, LA_BLOCK);
        audio_write_block(stereo);
    }
}

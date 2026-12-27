/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_SYNTH_COMMANDS_H
#define SND2LPT_SYNTH_COMMANDS_H

#include "py32_config.h"
#include "square_synth.h"
#include "ay_synth.h"
#include "sid_synth.h"
#include "midi_synth.h"
#include "opl2_fast.h"
#ifdef SND2LPT_OPL3
#include "opl3_fast.h"
#endif

_Static_assert(OPL2F_BLOCK_SAMPLES == MIDI_BLOCK_SAMPLES, "Synth block size mismatch");

/* Only one synth engine is active at a time. */
typedef union {
    tandy_synth_t tandy;
    cms_synth_t   cms;
    ay_synth_t    ay;
    sid_synth_t   sid;
    midi_synth_t  midi;
    opl2_fast_t   opl2;
#ifdef SND2LPT_OPL3
    opl3_fast_t   opl3;
#endif
} vox_synth_mem_t;

static inline void synth_write_command(vox_synth_mem_t *synth, uint8_t *opl2_addr,
                                       vox_dev_id_t dev, uint16_t word) {
    uint8_t target = (uint8_t)(word >> 9);
    uint8_t strobe = (uint8_t)((word >> 8) & 1u);
    uint8_t value = (uint8_t)word;

    switch (dev) {
#ifdef SND2LPT_OPL3
    case VOX_DEV_OPL3:
        if (strobe) {
            opl3_fast_write(&synth->opl3, synth->opl3.address, value);
        } else {
            synth->opl3.address = (target << 8) | value;
        }
        break;
#endif
    case VOX_DEV_OPL2:
        if (strobe) {
            opl2_fast_write(&synth->opl2, *opl2_addr, value);
        } else {
            *opl2_addr = value;
        }
        break;
    case VOX_DEV_TANDY:
        tandy_synth_write(&synth->tandy, value);
        break;
    case VOX_DEV_CMS:
        cms_synth_write(&synth->cms, target, strobe, value);
        break;
    case VOX_DEV_MIDI:
        if (strobe) {
            midi_synth_write_cmd(&synth->midi, value);
        } else {
            midi_synth_write_byte(&synth->midi, value);
        }
        break;
    case VOX_DEV_SID:
        if (target == 0u) {
            if (strobe) {
                sid_synth_write(&synth->sid, synth->sid.reg_addr, value);
            } else {
                synth->sid.reg_addr = value & 0x1Fu;
            }
        } else if (strobe) {
            sid_synth_reset(&synth->sid);
        }
        break;
    case VOX_DEV_AY:
        if (target < 2u) {
            ay_synth_write(&synth->ay, target, strobe, value);
        } else if (strobe) {
            ay_synth_reset(&synth->ay);
        } else {
            ay_synth_write_dac(&synth->ay, value);
        }
        break;
    default:
        break;
    }
}

#endif /* SND2LPT_SYNTH_COMMANDS_H */

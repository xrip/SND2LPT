/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Native part and poly allocation based on Munt. See NOTICE.md. */
#include <string.h>
#include "roland.h"

LaEngine la;

const uint8_t la_bit_index[32] = {
    0,1,28,2,29,14,24,3,30,22,20,15,25,17,4,8,
    31,27,13,23,21,19,16,7,26,12,18,6,11,5,10,9
};

static const LaTimbre *timbre(unsigned number) {
    if (number < 128) return &la.bank->factory[number].timbre;
    if (number < 192) return &la.memory[number - 128].timbre;
    return &la.bank->factory[number - 64].timbre;
}

static void release(unsigned index, bool steal) {
    LaNote *note = &la.note[index];
    if (note->state == STEALING || (!steal && note->state == RELEASING)) return;
    note->state = steal ? STEALING : RELEASING;
    if (steal) la.aborting = index;
    for (uint32_t mask = note->mask; mask; mask &= mask - 1u) {
        la_voice_release(&la.voice[la_first(mask)], steal);
    }
}

static void pedal(unsigned part, bool down) {
    LaPart *p = &la.part[part];
    if (p->pedal && !down) {
        for (unsigned i = p->first; i != LA_NONE; i = la.note[i].next) {
            if (la.note[i].state == PEDAL) release(i, false);
        }
    }
    p->pedal = down;
}

static void controllers(unsigned part) {
    ++la.level_version;
    LaPart *p = &la.part[part];
    p->modulation = 0;
    p->expression = 100;
    p->bend = 0;
    pedal(part, false);
}

static void stop(unsigned part, bool all) {
    const LaPart *p = &la.part[part];
    for (unsigned i = p->first; i != LA_NONE; i = la.note[i].next) {
        LaNote *note = &la.note[i];
        if (all) release(i, false);
        else if (note->sustain && note->state == KEY_DOWN) {
            if (p->pedal) note->state = PEDAL;
            else release(i, false);
        }
    }
}

void la_reset_part(unsigned part) {
    stop(part, true);
    controllers(part);
}

void la_set_timbre(unsigned part) {
    ++la.level_version;
    const LaPatch *patch = &la.temp[part].patch;
    la.part[part].pedal = 0;
    stop(part, true);
    la.tones[part] = *timbre(patch->group * 64u + patch->number);
}

void la_reset(unsigned model) {
#if LA_XIP_STREAM
    la_pcm_cache_reset();
#endif
    memset(&la, 0, sizeof la);
    la.model = model;
    la.bank = &la_banks[model];
    la.aborting = LA_NONE;
    la.free_count = LA_PARTIALS;
    for (unsigned i = 0; i < LA_PARTIALS; ++i) {
        la.free_slot[i] = LA_PARTIALS - i - 1u;
        la.voice[i].freq.jitter = 0x9E3779B9u * (i + 1u);
    }
    for (unsigned i = 0; i < 128; ++i) {
        la.patches[i] = (LaPatch){i / 64, i % 64, 24, 50, 12, 0, 1, 0};
    }
    memcpy(la.rhythm, la.bank->rhythm, sizeof la.rhythm);
    la.system = (LaSystem){.tune = 74, .mode = 0, .time = 5, .level = 3, .volume = 100};
    memcpy(la.system.reserve, la.bank->reserve, LA_PARTS);
    for (unsigned i = 0; i < LA_PARTS; ++i) {
        la.system.channel[i] = i + 1;
        la.part[i] = (LaPart){.expression = 100, .rpn = 0xFFFF, .first = LA_NONE};
        LaTemp *temp = &la.temp[i];
        temp->pan = la.bank->pan[i];
        temp->volume = 80;
        temp->pad[1] = 127;
        temp->patch = la.patches[i == LA_DRUMS ? 0 : la.bank->program[i]];
        if (i != LA_DRUMS) la_set_timbre(i);
    }
    la_parser_reset();
    la_reverb_reset();
}

/* The last freed slot is reused first. Its index also determines LA32 phase inversion. */
void la_commit(unsigned index) {
    LaVoice *v = &la.voice[index];
    LaPart *part = &la.part[v->part];
    LaNote *note = &la.note[v->note];
    uint32_t bit = 1u << index;
    la.jobs &= ~bit;
    la.heavy &= ~bit;
    la.free_slot[la.free_count++] = index;
    --part->count;
    note->mask &= ~bit;
    if (v->pair != LA_NONE) {
        la.voice[v->pair].pair = LA_NONE;
        la.voice[v->pair].level_version = la.level_version - 1u;
    }
    if (note->mask) return;
    uint8_t *link = &part->first;
    while (*link != v->note) link = &la.note[*link].next;
    *link = note->next;
    if (la.aborting == v->note) la.aborting = LA_NONE;
}

static unsigned first_note(unsigned part, unsigned state) {
    for (unsigned i = la.part[part].first; i != LA_NONE; i = la.note[i].next) {
        if (la.note[i].state == state) return i;
    }
    return LA_NONE;
}

static unsigned victim(unsigned part, bool prefer_release) {
    unsigned i = prefer_release ? first_note(part, RELEASING) : LA_NONE;
    if (i == LA_NONE) i = first_note(part, PEDAL);
    return i == LA_NONE ? la.part[part].first : i;
}

static bool over_reserve(unsigned part) {
    return la.part[part].count > la.system.reserve[part];
}

static unsigned steal_note(unsigned part, unsigned need) {
    unsigned limit = la.system.reserve[part];
    unsigned playing = la.part[part].count;
    for (unsigned i = la.part[part].first; i != LA_NONE; i = la.note[i].next) {
        if (la.note[i].state == RELEASING) playing -= __builtin_popcount(la.note[i].mask);
    }
    bool over = playing + need > limit;
    if (la.model == LA_CM32L) {
        for (int p = LA_DRUMS - 1; p >= 0; --p) {
            if (!over_reserve(p)) continue;
            unsigned i = first_note(p, RELEASING);
            if (i != LA_NONE) return i;
        }
    }
    if (over && (la.temp[part].patch.assign & 1)) return LA_NONE;
    if (la.model == LA_MT32 && over && need <= limit) return victim(part, true);
    int lowest = over && part != LA_DRUMS ? (int)part : 0;
    for (int p = LA_DRUMS - 1; p >= lowest; --p) {
        if (over_reserve(p)) return victim(p, la.model == LA_MT32);
    }
    if ((!over || part == LA_DRUMS || la.model == LA_MT32) && over_reserve(LA_DRUMS)) {
        return victim(LA_DRUMS, la.model == LA_MT32);
    }
    if (over && need > limit) return LA_NONE;
    return victim(part, la.model == LA_MT32);
}

static unsigned shifted_key(unsigned part, unsigned key) {
    if (la.model == LA_MT32 || part == LA_DRUMS) return key;
    key += la.temp[part].patch.shift;
    while (key < 36) key += 12;
    while (key > 132) key -= 12;
    return key - 24;
}

static void note_off(unsigned part, unsigned key) {
    const LaPart *p = &la.part[part];
    for (unsigned i = p->first; i != LA_NONE; i = la.note[i].next) {
        LaNote *note = &la.note[i];
        if (note->key != key || (!note->sustain && key) || note->state >= RELEASING) continue;
        if (p->pedal && key) {
            if (note->state == PEDAL) continue;
            note->state = PEDAL;
        } else {
            release(i, false);
        }
        break;
    }
}

static uint32_t pan_gains(unsigned pan, unsigned slot, bool split, bool second) {
    if (split) {
        pan = second ? (pan > 7 ? 14 : 2 * pan) : (pan < 8 ? 0 : 2 * (pan - 7));
    } else {
        pan &= 14u;
    }
    int left = (pan * 8192u + 7u) / 14u;
    int right = 8192 - left;
    if (slot & 4u) {
        left = -left;
        right = -right;
    }
    return (uint16_t)left | ((uint32_t)(uint16_t)right << 16);
}

static void note_on(unsigned part, unsigned key, unsigned velocity) {
    /* Roland structure number selects the PCM sources and the pair connection. */
    static const struct { uint8_t pcm_mask, mix; } structures[] = {
        {0, LA_ADD},       {0, LA_RING_MIXED}, {2, LA_ADD}, {2, LA_RING_MIXED},
        {1, LA_RING_MIXED},{3, LA_ADD},        {3, LA_RING_MIXED},
        {0, LA_SPLIT},     {3, LA_SPLIT},
        {0, LA_RING_ONLY}, {2, LA_RING_ONLY}, {1, LA_RING_ONLY}, {3, LA_RING_ONLY}
    };
    const LaTemp *temp = &la.temp[part];
    const LaRhythm *drum = NULL;
    const LaTimbre *tone;
    if (part == LA_DRUMS) {
        if (key < 24 || key > 108) return;
        drum = &la.rhythm[key - 24];
        unsigned number = drum->instrument;
        if (number >= (la.model == LA_MT32 ? 94u : 127u)) return;
        if (number == 70 || number == 71) {
            note_off(part, 0);
            key = 71 - number;
        }
        tone = timbre(128 + number);
    } else {
        tone = &la.tones[part];
    }
    unsigned needed = __builtin_popcount(tone->mask);
    if (!needed) return;
    LaPart *p = &la.part[part];
    if (!(temp->patch.assign & 2u)) {
        for (unsigned i = p->first; i != LA_NONE; i = la.note[i].next) {
            if (la.note[i].key == key) {
                release(i, true);
                return;
            }
        }
    }
    if (needed > la.free_count) {
        unsigned index = steal_note(part, needed);
        if (index != LA_NONE) release(index, true);
        return;
    }
    unsigned index = 0;
    while (la.note[index].mask) ++index;
    LaNote *note = &la.note[index];
    uint8_t *link = &p->first;
    if (!(temp->patch.assign & 1u)) {
        while (*link != LA_NONE) link = &la.note[*link].next;
    }
    *note = (LaNote){.key = key, .sustain = !tone->one_shot, .next = *link};
    *link = index;
    uint8_t slots[4] = {LA_NONE, LA_NONE, LA_NONE, LA_NONE};
    for (unsigned i = 0; i < 4; ++i) {
        if (tone->mask & (1u << i)) slots[i] = la.free_slot[--la.free_count];
    }
    for (unsigned i = 0; i < 4; ++i) {
        unsigned slot = slots[i];
        if (slot == LA_NONE) continue;
        unsigned structure = tone->structure[i >> 1];
        unsigned mix = structures[structure].mix;
        bool second = i & 1;
        LaVoice *v = &la.voice[slot];
        uint32_t jitter = v->freq.jitter;
        memset(v, 0, sizeof *v);
        v->freq.jitter = jitter;
        v->param = &tone->partial[i];
        v->drum = drum;
        v->key = key;
        v->velocity = velocity;
        v->part = part;
        v->note = index;
        v->sustain = note->sustain;
        v->wet = drum ? drum->reverb : temp->patch.reverb;
        v->pan = pan_gains(drum ? drum->pan : temp->pan, slot, mix == LA_SPLIT, second);
        v->mix = mix;
        v->pair = mix == LA_RING_MIXED || mix == LA_RING_ONLY ? slots[i ^ 1] : LA_NONE;
        v->slave = second && v->pair != LA_NONE;
        const LaWave *wave = NULL;
        if (structures[structure].pcm_mask & (second ? 1 : 2)) {
            unsigned number = v->param->wg.pcm;
            if (la.model == LA_CM32L && v->param->wg.waveform > 1) number += 128;
            wave = &la.bank->wave[number];
        }
        la_voice_start(v, wave);
        note->mask |= 1u << slot;
        if (!v->slave) {
            la.jobs |= 1u << slot;
            if (!v->pcm || v->pair != LA_NONE) la.heavy |= 1u << slot;
        }
    }
    p->count += needed;
}

bool la_ready(void) {
    return !la.pending;
}

void la_retry(void) {
    while (la.pending && la.aborting == LA_NONE) {
        la.event = 1;
        unsigned p = la_first(la.pending);
        note_on(p, shifted_key(p, la.pending_key), la.pending_velocity);
        if (la.aborting == LA_NONE) la.pending &= la.pending - 1u;
    }
}

static void control(unsigned part, unsigned cc, unsigned value) {
    LaPart *p = &la.part[part];
    LaTemp *temp = &la.temp[part];
    switch (cc) {
    case 1: p->modulation = value; break;
    case 6: if (!p->rpn) temp->patch.bend = value > 24 ? 24 : value; break;
    case 7: temp->volume = value * 100u / 127u; ++la.level_version; break;
    case 10: temp->pan = la.model == LA_MT32 ? value / 9u : value * 2u / 17u; break;
    case 11: p->expression = value * 100u / 127u; ++la.level_version; break;
    case 64: pedal(part, value >= 64); break;
    case 98:
    case 99: p->rpn = 0xFFFF; break;
    case 100: p->rpn = (p->rpn & 0xFF00) | value; break;
    case 101: p->rpn = (p->rpn & 0xFF) | (value << 8); break;
    case 121: controllers(part); break;
    case 123: stop(part, false); break;
    case 124: case 125: case 126: case 127:
        pedal(part, false);
        stop(part, false);
        break;
    }
}

void la_message(unsigned status, unsigned a, unsigned b) {
    la.event = 1;
    for (unsigned p = 0; p < LA_PARTS; ++p) {
        if (la.system.channel[p] != (status & 15)) continue;
        switch (status >> 4) {
        case 9:
            if (b) {
                la.pending |= 1u << p;
                la.pending_key = a;
                la.pending_velocity = b;
                break;
            }
            /* fall through */
        case 8: note_off(p, shifted_key(p, a)); break;
        case 11: control(p, a, b); break;
        case 12:
            if (p != LA_DRUMS) {
                la.temp[p].patch = la.patches[a];
                la_set_timbre(p);
            }
            break;
        case 14:
            la.part[p].bend = (((int)(a | (b << 7)) - 8192) * (int)la.temp[p].patch.bend * 683) >> 14;
            break;
        }
    }
    la_retry();
}

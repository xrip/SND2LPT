/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Integer Boss reverb based on Munt's BReverbModel. See NOTICE.md. */
#include <string.h>
#include "roland.h"

/* The longest delay and the other three modes never run together. */
enum { DELAY_SIZE = 16003 };
static int16_t memory[DELAY_SIZE];
static uint16_t cursor[7];

void la_reverb_reset(void) {
    memset(memory, 0, sizeof memory);
    memset(cursor, 0, sizeof cursor);
}

static inline int mul(int x, int gain) {
    return (x * gain) >> 8;
}

static inline int tap(const int16_t *line, unsigned n, unsigned pos, unsigned delay) {
    return line[(pos < delay ? n : 0) + pos - delay];
}

static void delay(const int16_t *send, int16_t *wet, unsigned frames) {
    static const uint16_t length[8] = {400,624,960,1488,2256,3472,5280,8000};
    static const uint8_t mt_input[16] = {16,16,32,32,32,32,32,32, 16,32,32,16,32,16,32,16};
    static const uint8_t output[8] = {8,24,40,64,96,128,168,248};
    unsigned time = la.system.time, level = la.system.level;
    int input = la.model == LA_MT32 ? mt_input[level + ((!time || (time == 1 && level == 1)) ? 8 : 0)]
                                    : (level ? 80 : 32);
    int gain = la.model == LA_CM32L && !level ? 24 : output[level];
    int feedback = level < 3 || time < 6 ? 104 : 96;
    unsigned left = length[time], right = left * 2;
    unsigned p = cursor[0];
    int last = tap(memory, DELAY_SIZE, p, 1);
    for (unsigned i = 0; i < frames; ++i) {
        int16_t x = (send[i * 2] >> 1) + (send[i * 2 + 1] >> 1);
        int echo = tap(memory, DELAY_SIZE, p, right + 1);
        last = (int16_t)(mul(last, 104) - mul(x, input) - mul(echo, feedback));
        memory[p] = last;
        wet[i * 2] = mul(tap(memory, DELAY_SIZE, p, left + 2), gain);
        wet[i * 2 + 1] = mul(tap(memory, DELAY_SIZE, p, right + 2), gain);
        if (++p == DELAY_SIZE) p = 0;
    }
    cursor[0] = p;
}

typedef struct {
    uint16_t size[7], left[3], right[3];
    uint8_t filter;
} Room;

static const Room rooms[] = {
    {{576,994,729,78,2040,2752,3629},   {2040,687,1814},  {1019,2072,1},    176},
    {{962,1324,809,176,2619,3545,4519}, {2618,1760,4518}, {1300,3532,2274}, 144},
    {{117,969,644,157,2259,2839,3539},  {2259,718,1769},  {1136,2128,1},    0},
    {{706,994,729,78,2349,2839,3632},   {2349,141,1960},  {1174,1570,145},  160},
    {{962,1324,809,176,2619,3545,4519}, {2618,1760,4518}, {1300,3532,2274}, 128},
    {{117,969,644,157,2259,2839,3539},  {2259,718,1769},  {1136,2128,1},    0},
};

static void room(const int16_t *send, int16_t *wet, unsigned frames) {
    static const uint8_t input[3][8] = {
        {160,160,160,160,176,176,176,208},
        {160,160,176,176,176,176,176,224},
        {160,160,176,176,176,176,192,224}
    };
    static const uint8_t output[2][8] = {
        {16,32,48,64,80,112,160,224}, {16,48,80,112,144,192,240,240}
    };
    static const uint8_t feedback[3][8] = {
        {40,72,96,120,128,136,144,152},
        {40,72,96,112,120,128,144,152},
        {48,88,120,136,160,184,192,208}
    };
    unsigned mode = la.system.mode, level = la.system.level;
    const Room *r = &rooms[3 * la.model + mode];
    int amp = la.model == LA_MT32 ? 128 : input[mode][level];
    int lpf = la.model == LA_MT32 || mode == 2 ? 128 : 96;
    int gain = output[la.model][level];
    int16_t link[LA_BLOCK];
    int32_t sum[LA_BLOCK * 2];
    int16_t *line = memory;
    unsigned n = r->size[0], p = cursor[0];
    int last = tap(line, n, p, 1);
    for (unsigned i = 0; i < frames; ++i) {
        int mono = (send[i * 2] >> 2) + (send[i * 2 + 1] >> 2);
        link[i] = line[p];
        last = mul((int16_t)(mul(last, r->filter) + mul(mono, amp)), lpf);
        line[p] = last;
        if (++p == n) p = 0;
    }
    cursor[0] = p;
    line += n;
    for (unsigned stage = 1; stage <= 3; ++stage) {
        n = r->size[stage];
        p = cursor[stage];
        unsigned run = frames < n - p ? frames : n - p;
        la_allpass(link, line + p, run);
        if (run < frames) la_allpass(link + run, line, frames - run);
        cursor[stage] = p + frames < n ? p + frames : p + frames - n;
        line += n;
    }
    bool plate = la.model == LA_CM32L && mode == 2;
    int factor = plate ? 32 : 96;
    for (unsigned stage = 0; stage < 3; ++stage) {
        unsigned curve = plate ? 2 : (!stage && (la.model == LA_MT32 || mode == 1));
        int fb = feedback[curve][la.system.time];
        n = r->size[4 + stage];
        p = cursor[4 + stage];
        last = tap(line, n, p, 1);
        unsigned l = (p < r->left[stage] ? n : 0) + p - r->left[stage];
        unsigned h = (p < r->right[stage] ? n : 0) + p - r->right[stage];
        unsigned i = 0;
        while (i < frames) {
            unsigned end = p > l ? p : l;
            if (end < h) end = h;
            unsigned span = n - end;
            if (span > frames - i) span = frames - i;
            const LaComb filter = {line + p, line + l, line + h, last, factor, fb, stage};
            last = la_comb(&filter, link + i, sum + 2 * i, span);
            p += span;
            l += span;
            h += span;
            if (p == n) p = 0;
            if (l == n) l = 0;
            if (h == n) h = 0;
            i += span;
        }
        cursor[4 + stage] = p;
        line += n;
    }
    for (unsigned i = 0; i < frames * 2; ++i) {
        wet[i] = mul(la_clamp(sum[i], -32768, 32767), gain);
    }
}

void la_reverb_render(const int16_t *send, int16_t *wet, unsigned frames) {
    if (!(la.system.time || la.system.level)) memset(wet, 0, frames * 2 * sizeof(*wet));
    else if (la.system.mode == 3) delay(send, wet, frames);
    else room(send, wet, frames);
}

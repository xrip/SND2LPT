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

static void delay_combine(int16_t *dry, const int16_t *send, int16_t *dst, unsigned frames) {
    static const uint16_t length[8] = {400,624,960,1488,2256,3472,5280,8000};
    static const uint8_t mt_input[16] = {16,16,32,32,32,32,32,32, 16,32,32,16,32,16,32,16};
    static const uint8_t output[8] = {8,24,40,64,96,128,168,248};
    unsigned time = la.system.time, level = la.system.level;
    int input = la.model == LA_MT32 ? mt_input[level + ((!time || (time == 1 && level == 1)) ? 8 : 0)]
                                    : (level ? 80 : 32);
    int gain = la.model == LA_CM32L && !level ? 24 : output[level];
    int feedback = level < 3 || time < 6 ? 104 : 96;
    int wet_gain = la.model == LA_CM32L ? 174 : 256;
    unsigned left = length[time], right = left * 2;
    unsigned p = cursor[0];
    int last = tap(memory, DELAY_SIZE, p, 1);
    for (unsigned i = 0; i < frames; ++i) {
        int16_t x = (send[i * 2] >> 1) + (send[i * 2 + 1] >> 1);
        int echo = tap(memory, DELAY_SIZE, p, right + 1);
        last = (int16_t)(mul(last, 104) - mul(x, input) - mul(echo, feedback));
        memory[p] = last;
        int16_t wl = mul(tap(memory, DELAY_SIZE, p, left + 2), gain);
        int16_t wr = mul(tap(memory, DELAY_SIZE, p, right + 2), gain);
        int16_t dl = la_unbias(dry[i * 2]);
        int16_t dr = la_unbias(dry[i * 2 + 1]);
        dst[i * 2] = la_clip(dl + send[i * 2] + ((wl * wet_gain) >> 8));
        dst[i * 2 + 1] = la_clip(dr + send[i * 2 + 1] + ((wr * wet_gain) >> 8));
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

/* Shared between cores during the parallel comb stage. */
static int16_t reverb_link[LA_BLOCK];
static int32_t comb_sum0[LA_BLOCK * 2];
static struct {
    const Room *room;
    int16_t *line;
    int16_t *dry;
    int factor, fb;
} comb_job;

static void run_comb(int16_t *line, unsigned stage, const Room *r,
                     int factor, int fb, unsigned out_stage, int32_t *sum, unsigned frames) {
    unsigned n = r->size[4 + stage];
    unsigned p = cursor[4 + stage];
    int last = tap(line, n, p, 1);
    unsigned l = (p < r->left[stage] ? n : 0) + p - r->left[stage];
    unsigned h = (p < r->right[stage] ? n : 0) + p - r->right[stage];
    unsigned i = 0;
    while (i < frames) {
        unsigned end = p > l ? p : l;
        if (end < h) end = h;
        unsigned span = n - end;
        if (span > frames - i) span = frames - i;
        const LaComb filter = {line + p, line + l, line + h, last, factor, fb, out_stage};
        last = la_comb(&filter, reverb_link + i, sum + 2 * i, span);
        p += span;
        l += span;
        h += span;
        if (p == n) p = 0;
        if (l == n) l = 0;
        if (h == n) h = 0;
        i += span;
    }
    cursor[4 + stage] = p;
}

void la_reverb_comb_worker(unsigned frames) {
    run_comb(comb_job.line, 0, comb_job.room, comb_job.factor, comb_job.fb, 0, comb_sum0, frames);
    int16_t *dry = comb_job.dry;
    for (unsigned i = 0; i < frames * 2; ++i) {
        dry[i] = la_unbias(dry[i]);
    }
}

static void room_combine(int16_t *dry, const int16_t *send, int16_t *dst, unsigned frames) {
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
    int wet_gain = la.model == LA_CM32L ? 174 : 256;
    int32_t sum[LA_BLOCK * 2];
    int16_t *line = memory;
    unsigned n = r->size[0], p = cursor[0];
    int last = tap(line, n, p, 1);
    for (unsigned i = 0; i < frames; ++i) {
        int mono = (send[i * 2] >> 2) + (send[i * 2 + 1] >> 2);
        reverb_link[i] = line[p];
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
        la_allpass(reverb_link, line + p, run);
        if (run < frames) la_allpass(reverb_link + run, line, frames - run);
        cursor[stage] = p + frames < n ? p + frames : p + frames - n;
        line += n;
    }
    bool plate = la.model == LA_CM32L && mode == 2;
    int factor = plate ? 32 : 96;
    unsigned curve0 = plate ? 2 : (la.model == LA_MT32 || mode == 1);
    unsigned curve12 = plate ? 2 : 0;
    int fb0 = feedback[curve0][la.system.time];
    int fb12 = feedback[curve12][la.system.time];

    /* Core 1 runs comb stage 0 and dry conversion while Core 0 runs stages 1 and 2. */
    comb_job.room = r;
    comb_job.line = line;
    comb_job.dry = dry;
    comb_job.factor = factor;
    comb_job.fb = fb0;
    la_worker_start(0, LA_BLOCK + frames);
    line += r->size[4];
    run_comb(line, 1, r, factor, fb12, 0, sum, frames);
    line += r->size[5];
    run_comb(line, 2, r, factor, fb12, 2, sum, frames);
    la_worker_wait();

    for (unsigned i = 0; i < frames * 2; ++i) {
        int16_t w = mul(la_clip(sum[i] + comb_sum0[i]), gain);
        dst[i] = la_clip(dry[i] + send[i] + ((w * wet_gain) >> 8));
    }
}

void la_reverb_output(int16_t *dry, const int16_t *send, int16_t *dst, unsigned frames) {
    if (!(la.system.time || la.system.level)) {
        for (unsigned i = 0; i < frames * 2; ++i) {
            dst[i] = la_clip(la_unbias(dry[i]) + send[i]);
        }
    } else if (la.system.mode == 3) {
        delay_combine(dry, send, dst, frames);
    } else {
        room_combine(dry, send, dst, frames);
    }
}

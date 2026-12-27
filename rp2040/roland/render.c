/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Split generation and ordered mixing follow PicoFaceCM. See NOTICE.md. */
#include "roland.h"

static _Alignas(4) int16_t samples[LA_PARTIALS][LA_BLOCK];
static uint8_t produced[LA_PARTIALS];
static int16_t dry[2 * LA_BLOCK], send[2 * LA_BLOCK];

/* A ring pair belongs to one worker. No worker touches another job's state. */
void la_generate(uint32_t jobs, unsigned frames) {
    while (jobs) {
        unsigned i = la_first(jobs);
        jobs &= jobs - 1;
        LaVoice *master = &la.voice[i];
        uint32_t jitter = master->freq.jitter;
        unsigned tick = master->freq.count;
        unsigned n = la_voice_output(master, samples[i], frames);
        if (master->pair != LA_NONE) {
            unsigned j = master->pair;
            LaVoice *slave = &la.voice[j];
            unsigned count = la_voice_output(slave, samples[j], n);
            if (count) la_ring(samples[i], samples[j], count, master->mix == LA_RING_MIXED);
            if (slave->ended && master->mix == LA_RING_ONLY) {
                /* Only the pitch timer seed survives slot reuse. Ignore the
                 * extra master samples computed beyond a ring-only pair. */
                while (tick < slave->ended) {
                    tick += la_pitch_period(&jitter);
                }
                master->freq.jitter = jitter;
                n = count;
                master->ended = slave->ended;
            }
        }
        produced[i] = n;
    }
}

static inline int16_t clip(int x) {
    return (int16_t)la_clamp(x, -32768, 32767);
}

/* Each half of the buffer visits slots in the same order. A partial can
 * stop in either half, even if the caller requested a full block. */
static inline uint32_t mix(uint32_t jobs, unsigned start, unsigned limit) {
    uint32_t ended = 0;
    while (jobs) {
        unsigned i = la_first(jobs);
        jobs &= jobs - 1u;
        const LaVoice *v = &la.voice[i];
        unsigned n = produced[i] < limit ? produced[i] : limit;
        if (n > start) la_mix((v->wet ? send : dry) + 2 * start, samples[i] + start, v->pan, n - start);
        if (!start && (v->ended || (v->pair != LA_NONE && la.voice[v->pair].ended))) ended |= 1u << i;
    }
    return ended;
}

void la_mix_tail(uint32_t jobs) {
    mix(jobs, LA_BLOCK / 2, LA_BLOCK);
}

/* Munt commits the first frame of a MIDI event separately. During an
 * abort it returns slots in frame order, otherwise in mixer order. */
static void release_slots(uint32_t ended) {
    bool timed = la.aborting != LA_NONE;
    unsigned frame = timed || la.event ? 1 : LA_BLOCK;
    while (ended) {
        unsigned next = LA_BLOCK;
        for (uint32_t m = ended; m; m &= m - 1u) {
            unsigned i = la_first(m);
            LaVoice *v = &la.voice[i];
            unsigned pair = v->pair;
            if (pair != LA_NONE && la.voice[pair].ended) {
                unsigned end = la.voice[pair].ended;
                if (end > frame) {
                    if (next > end) next = end;
                    continue;
                }
                la_commit(pair);
                pair = LA_NONE;
            }
            if (v->ended > frame) {
                if (next > v->ended) next = v->ended;
                continue;
            }
            if (v->ended) {
                la_commit(i);
                if (pair != LA_NONE) la_commit(pair);
            }
            ended &= ~(1u << i);
        }
        frame = timed ? next : LA_BLOCK;
    }
}

/* The slot mix is stable until a note starts or a partial ends. */
static uint32_t worker_jobs(uint32_t jobs) {
    if (la.remote || !(jobs & (jobs - 1u))) return la.remote;
    int balance = 0;
    while (jobs) {
        unsigned i = la_first(jobs);
        jobs &= jobs - 1u;
        const LaVoice *v = &la.voice[i];
        int cost = v->pcm ? 3 : 5;
        if (v->pair != LA_NONE) cost += la.voice[v->pair].pcm ? 2 : 5;
        if (balance > 0) {
            la.remote |= 1u << i;
            balance -= cost;
        } else {
            balance += cost;
        }
    }
    return la.remote;
}

static unsigned render_block(int16_t *dst, unsigned frames) {
    int16_t wet[2 * LA_BLOCK];
    uint32_t jobs = la.jobs;
    uint32_t abort = la.aborting == LA_NONE ? 0 : la.note[la.aborting].mask & jobs;
    if (abort) {
        la_generate(abort, frames);
        unsigned last = 0;
        for (uint32_t m = abort; m; m &= m - 1u) {
            unsigned end = la.voice[la_first(m)].ended;
            if (!end) {
                last = frames;
                break;
            }
            if (last < end) last = end;
        }
        frames = last;
    }
    uint32_t remote = worker_jobs(jobs) & ~abort;
    if (remote) la_worker_start(remote, frames);
    la_generate(jobs & ~(remote | abort), frames);
    for (unsigned i = 0; i < frames * 2; ++i) dry[i] = send[i] = INT16_MIN;
    if (remote) la_worker_wait();

    bool split = remote && frames == LA_BLOCK;
    if (split) la_worker_start(jobs, LA_MIX_TAIL);
    uint32_t ended = mix(jobs, 0, split ? LA_BLOCK / 2 : frames);
    if (split) la_worker_wait();
    if (ended) release_slots(ended);
    la.event = 0;
    for (unsigned i = 0; i < frames * 2; ++i) send[i] = clip(2 * (int16_t)(send[i] ^ 0x8000));
    la_reverb_render(send, wet, frames);
    int gain = la.model == LA_CM32L ? 174 : 256;
    for (unsigned i = 0; i < frames * 2; ++i) {
        dst[i] = clip(clip(2 * (int16_t)(dry[i] ^ 0x8000)) + send[i] + ((wet[i] * gain) >> 8));
    }
    return frames;
}

void la_render(int16_t *stereo, unsigned frames) {
    while (frames) {
        /* A stolen note can split a block. Keep the following block on its
         * original boundary because slot reuse depends on the commit order. */
        unsigned left = frames < LA_BLOCK ? frames : LA_BLOCK;
        frames -= left;
        do {
            unsigned n = render_block(stereo, left);
            if (la.pending) la_retry();
            stereo += 2 * n;
            left -= n;
        } while (left);
    }
}

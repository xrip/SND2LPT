/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Split generation and ordered mixing follow PicoFaceCM. See NOTICE.md. */
#include "roland.h"

static _Alignas(4) int16_t samples[LA_PARTIALS][LA_BLOCK];
static uint8_t produced[LA_PARTIALS];
static int16_t dry[2 * LA_BLOCK], send[2 * LA_BLOCK];
static volatile uint32_t work_pool;

/* A ring pair belongs to one worker. No worker touches another job's state. */
static void generate_one(unsigned i, unsigned frames) {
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

static void generate_mask(uint32_t jobs, unsigned frames) {
    while (jobs) {
        unsigned i = la_first(jobs);
        jobs &= jobs - 1u;
        generate_one(i, frames);
    }
}

/* Claim heavy synth and ring jobs first so no slow voice trails at the end. */
void la_generate_pool(uint32_t heavy, unsigned frames) {
    for (;;) {
        la_work_lock();
        uint32_t m = work_pool;
        uint32_t pick = m & heavy;
        if (!pick) pick = m;
        uint32_t bit = pick & (0u - pick);
        if (bit) {
            work_pool = m ^ bit;
            la_work_unlock();
            generate_one(la_first(bit), frames);
            continue;
        }
        la_work_unlock();
        return;
    }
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
    for (unsigned i = LA_BLOCK; i < LA_BLOCK * 2; ++i) send[i] = la_unbias(send[i]);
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

static unsigned render_block(int16_t *dst, unsigned frames) {
    uint32_t jobs = la.jobs;
#if LA_XIP_STREAM
    if (la_pcm_active && jobs) la_pcm_cache_bind();
#endif
    uint32_t abort = la.aborting == LA_NONE ? 0 : la.note[la.aborting].mask & jobs;
    if (abort) {
        generate_mask(abort, frames);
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
    uint32_t rest = jobs & ~abort;
    if (rest & (rest - 1u)) {
        uint32_t heavy = la.heavy & rest;
        work_pool = rest;
        la_worker_start(heavy, frames);
        la_generate_pool(heavy, frames);
        for (unsigned i = 0; i < frames * 2; ++i) dry[i] = send[i] = INT16_MIN;
        la_worker_wait();
    } else {
        generate_mask(rest, frames);
        for (unsigned i = 0; i < frames * 2; ++i) dry[i] = send[i] = INT16_MIN;
    }
#if LA_XIP_STREAM
    if (la_pcm_active) la_pcm_cache_kick();
#endif

    bool split = (jobs & (jobs - 1u)) && frames == LA_BLOCK;
    if (split) la_worker_start(jobs, LA_MIX_TAIL);
    uint32_t ended = mix(jobs, 0, split ? LA_BLOCK / 2 : frames);
    unsigned send_n = split ? LA_BLOCK : frames * 2;
    for (unsigned i = 0; i < send_n; ++i) send[i] = la_unbias(send[i]);
    if (split) la_worker_wait();
    if (ended) release_slots(ended);
    la.event = 0;
    la_reverb_output(dry, send, dst, frames);
#if LA_XIP_STREAM
    if (la_pcm_active) la_pcm_cache_kick();
#endif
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

/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Native LA32 control path derived from Munt's TVA, TVF, TVP and LA32Ramp.
 * See NOTICE.md. */
#include <string.h>
#include "roland.h"

enum { BASIC, ATTACK, POINT2, POINT3, POINT4, SUSTAIN, RELEASE, DEAD };

static int key_time(unsigned key, unsigned follow) {
    return follow ? ((int)key - 60) >> (5 - follow) : 0;
}

/* The chip signals the controller seven samples after the target. Calculate
 * the distance here so the assembly loops never test ramp crossings. */
static void ramp(LaRamp *r, uint8_t target, uint8_t speed, unsigned phase) {
    r->target = target;
    r->phase = phase;
    if (!speed) {
        r->delta = 0;
        r->remaining = UINT32_MAX;
        return;
    }
    int32_t delta = la_ramp_step[speed & 127u];
    int32_t distance = ((int32_t)target << 18) - r->value;
    if (speed & 128u) {
        distance = -distance;
        ++delta;
        r->delta = -delta;
    } else {
        r->delta = delta;
    }
    r->remaining = distance <= 0 ? 1u : ((uint32_t)distance + delta - 1) / (uint32_t)delta;
}

static inline bool tick(LaRamp *r) {
    if (--r->remaining) {
        r->value += r->delta;
        return false;
    }
    if (!r->delta) {
        if (r->phase != SUSTAIN && r->phase != DEAD) return true;
        /* A stationary ramp can run for more than 2^32 samples. */
        r->remaining = UINT32_MAX;
        return false;
    }
    r->value = r->target << 18;
    r->delta = 0;
    r->remaining = 7;
    return false;
}

static inline void skip(LaRamp *r, unsigned n) {
    r->remaining -= n;
    r->value += r->delta * (int)n;
}

static void envelope_segment(LaRamp *r, int target, int time, unsigned phase, bool amplitude) {
    int diff = target - r->target;
    int speed = target >= r->target ? 255 : 127;
    if (time > 0) {
        bool wrap = amplitude && !target && diff == 0;
        if (diff == 0) {
            diff = target ? -1 : 1;
            target += diff;
        }
        int distance = diff < 0 ? -diff : diff;
        /* The amplitude controller wraps a zero-to-zero step to index 255. */
        speed = la_time[wrap ? 255 : distance] - time;
        if (speed < 1) speed = 1;
        if (diff < 0 || wrap) speed |= 128;
    }
    ramp(r, target, speed, phase);
}

static int bias_distance(int key, uint8_t point) {
    int d = point & 64u ? key - (point - 31) : point + 33 - key;
    return d > 0 ? d : 0;
}

static int update_level(LaVoice *v) {
    int level = 155;
    bool bypass = v->slave;
    if (la.model == LA_MT32 && v->pair != LA_NONE && v->mix == LA_RING_ONLY) bypass = true;
    if (!bypass) {
        level -= la_master[la.system.volume] + la_level[la.temp[v->part].volume]
               + la_level[la.part[v->part].expression];
        if (v->drum) level -= la_level[v->drum->volume];
    }
    level -= v->bias + la_level[v->param->tva.level] + (v->param->tvf.resonance >> 1);
    v->level_version = la.level_version;
    v->level = level > 0 ? level : 0;
    return v->level;
}

static inline int basic_level(LaVoice *v) {
    return v->level_version == la.level_version ? v->level : update_level(v);
}

static void start_amplitude(LaVoice *v) {
    static const uint8_t coeff[] = {255,187,137,100,74,54,40,29,21,15,10,5,0};
    const LaTVA *a = &v->param->tva;
    int sensitivity = a->velocity - 50;
    v->bias = ((bias_distance(v->key, a->point1) * coeff[a->bias1]) >> 5)
            + ((bias_distance(v->key, a->point2) * coeff[a->bias2]) >> 5)
            + (sensitivity < 0 ? -sensitivity : sensitivity)
            - ((sensitivity * (v->velocity - 64)) >> 6);
    v->amp.key_time = key_time(v->key, a->follow);
    int target = update_level(v);
    if (!a->time[0]) target += a->env[0];
    ramp(&v->amp, target, 255, a->time[0] ? BASIC : ATTACK);
}

static void amp_interrupt(LaVoice *v) {
    LaRamp *r = &v->amp;
    const LaTVA *a = &v->param->tva;
    unsigned phase = r->phase + 1u;
    if (phase >= DEAD || (phase >= SUSTAIN && !a->env[3])) {
        r->phase = DEAD;
        r->remaining = 1;
        return;
    }
    if (phase >= SUSTAIN) {
        if (v->sustain) ramp(r, basic_level(v) + a->env[3], 0, SUSTAIN);
        else ramp(r, 0, a->time[4] ? -a->time[4] : 1, RELEASE);
        return;
    }
    unsigned i = r->phase;
    int level = basic_level(v) + a->env[i];
    if (!a->env[3] && (phase == POINT4 || la.model == LA_CM32L)) {
        unsigned j = i;
        while (j < 4 && !a->env[j]) ++j;
        if (j == 4) level = 0;
    }
    int time = a->time[i];
    if (phase == ATTACK) {
        time -= (v->velocity - 64) >> (6 - a->time_velocity);
        if (time <= 0 && a->time[i]) time = 1;
    } else {
        time -= r->key_time;
    }
    envelope_segment(r, level, time, phase, true);
}

static void sustain_level(LaVoice *v, unsigned frames) {
    LaRamp *r = &v->amp;
    const LaTVA *a = &v->param->tva;
    if (r->phase != SUSTAIN || !a->env[3]) return;
    int target = basic_level(v) + a->env[3];
    if ((target << 18) == r->value) {
        /* The next pitch tick is at least eight samples away. Only keep the
         * interrupt if a MIDI write can arrive before the unchanged level settles. */
        r->target = target;
        if (frames > 8) return;
        r->phase = POINT4;
        r->remaining = 8;
        return;
    }
    int diff = target - r->target;
    int speed = la_time[diff < 0 ? -diff : diff] - 2;
    if ((target << 18) < r->value) speed |= 128;
    ramp(r, target, speed, POINT4);
}

static void start_filter(LaVoice *v) {
    static const int8_t bias[] = {85,42,21,16,10,5,2,0,-2,-5,-10,-16,-21,-74,-85};
    static const int8_t slope[] = {-21,-10,-5,0,2,5,8,10,13,16,18,21,26,32,42,21,21};
    const LaTVF *f = &v->param->tvf;
    int key = v->key - 60;
    int cut = (slope[f->follow] - slope[v->param->wg.follow]) * key
            - bias_distance(v->key, f->bias_point) * bias[f->bias_level]
            + 16 * f->cutoff - 800;
    if (cut >= 0) {
        int limit = 3584 - (v->freq.base >> 4);
        if (cut > limit) cut = limit;
    } else if (la.model == LA_MT32) {
        if (cut <= -1024) cut = -400;
    } else if (cut < -2048) {
        cut = -2048;
    }
    v->base_cutoff = la_clamp((cut + 2056) >> 4, 0, 255) << 18;
    int depth = ((v->velocity * f->velocity) >> 6) + 109 - f->velocity
              + (key >> (4 - f->depth_follow));
    v->filter_depth = la_clamp((depth * f->depth) >> 6, 0, 255);
    v->filter.key_time = key_time(v->key, f->time_follow);
    int target = (v->filter_depth * f->level[0]) >> 8;
    int time = f->time[0] - v->filter.key_time;
    int speed = time <= 0 ? 255 : la_time[target] - time;
    ramp(&v->filter, target, speed < 1 ? 1 : speed, ATTACK);
}

static void filter_interrupt(LaVoice *v) {
    LaRamp *r = &v->filter;
    const LaTVF *f = &v->param->tvf;
    unsigned i = r->phase;
    if (i == RELEASE) {
        ramp(r, 0, 0, DEAD);
    } else if (i == POINT4) {
        if (v->sustain) ramp(r, v->filter_depth * f->level[3] >> 8, 0, SUSTAIN);
        else ramp(r, 0, f->time[4] ? -f->time[4] : 1, RELEASE);
    } else {
        envelope_segment(r, v->filter_depth * f->level[i] >> 8, f->time[i] - r->key_time, i + 1, false);
    }
}

static int pitch_target(const LaVoice *v, unsigned point) {
    const LaPitchEnv *env = &v->param->pitch;
    unsigned reverse = 127 - v->velocity;
    unsigned sensitivity = env->velocity;
    unsigned scaled = sensitivity == 0 ? 0 : sensitivity <= 3 ? reverse << (5 + sensitivity)
                       : (reverse << 8) >> ((3u - sensitivity) & 31u);
    int velocity = ((32768u - scaled) * 21845u) >> 15;
    return ((env->level[point] - 50) * velocity) >> (16 - env->depth);
}

static void start_pitch(LaVoice *v, const LaWave *wave) {
    static const int16_t follow[] = {-8192,-4096,-2048,0,1024,2048,3072,4096,5120,6144,
                                     7168,8192,10240,12288,16384,8198,8226};
    const LaWG *wg = &v->param->wg;
    const LaPatch *patch = &la.temp[v->part].patch;
    const LaPitchEnv *env = &v->param->pitch;
    LaPitch *f = &v->freq;
    int key = v->key - 60;
    int base = (key * 4096 + (key < 0 ? -6 : 6)) / 12;
    base = (base * follow[wg->follow]) >> 13;
    base += (wg->coarse - 36) * 4096 / 12 + (wg->fine - 50) * 4096 / 1200;
    if (la.model == LA_MT32) base += (patch->shift - 24) * 4096 / 12;
    base += (patch->fine - 50) * 4096 / 1200;
    base += wave ? wave->pitch : ((wg->waveform & 1) ? 33037 : 37133);
    f->base = la.model == LA_MT32 ? (uint16_t)base : la_clamp(base, 0, 59392);
    f->target = f->offset = pitch_target(v, 0);
    f->key_time = key_time(v->key, env->follow);
    f->pitch = UINT16_MAX;
}

static void pitch_slide(LaPitch *f, int duration) {
    static const uint16_t divisors[] = {34078,37162,40526,44194,48194,52556,57312,62499};
    unsigned t = duration - 1;
    unsigned power = t >> 3;
    unsigned div = divisors[t & 7];
    int delta = f->target + f->lfo - f->offset;
    bool falling = delta < 0;
    if (delta > 32767 || delta < -32768) delta = 32767;
    uint32_t mag = (uint32_t)(falling ? -delta : delta) << 16;
    unsigned shifts = mag ? (unsigned)__builtin_clz(mag) : 31u;
    uint32_t normalized = ((mag << shifts) >> 1) & 0xFFFF0000u;
    int speed = (normalized / div) >> 1;
    f->change = falling ? -speed : speed;
    f->shifts = shifts + power + 2;
    /* Low keys can extend the duration beyond the 12-bit timer scale. */
    unsigned ticks = div >> ((12u - power) & 31u);
    if (ticks > 32767u) ticks = 32767u;
    f->finish = (uint16_t)((f->ticks >> 8) + ticks);
}

static void pitch_point(LaVoice *v) {
    LaPitch *f = &v->freq;
    const LaParam *p = v->param;
    for (;;) {
        f->offset = f->target + f->lfo;
        if (f->phase == 3) {
            int depth = p->lfo_depth + ((la.part[v->part].modulation * p->lfo_mod) >> 7);
            f->lfo = f->change > 0 ? -2 * depth : 2 * depth;
            pitch_slide(f, 101 - p->lfo_rate);
            return;
        }
        if (f->phase == 6) return;
        ++f->phase;
        unsigned index = f->phase == 6 ? 4 : f->phase;
        f->target = pitch_target(v, index);
        int duration = p->pitch.time[index - 1] - f->key_time;
        if (duration > 0) {
            pitch_slide(f, duration);
            return;
        }
    }
}

static inline int clamp_pitch(int value) {
    if (la.model == LA_MT32) value = (uint16_t)value;
    return la_clamp(value, 0, 59392);
}

static void pitch_tick(LaVoice *v, int base, unsigned frames) {
    LaPitch *f = &v->freq;
    f->ticks = (f->ticks + f->tick_step) & 0xFFFFFFu;
    /* Per-slot timing keeps the result independent of which core takes the job. */
    f->count = la_pitch_period(&f->jitter);
    f->tick_step = (250u * f->count) >> 4;
    int remaining = (int16_t)((f->ticks >> 8) - f->finish);
    if (f->phase == 5) {
        f->phase = 6;
        f->target = pitch_target(v, 4);
        int time = v->param->pitch.time[3] - f->key_time;
        if (time > 0) pitch_slide(f, time);
        else f->offset = f->target;
    } else if (!f->phase || remaining >= 0) {
        pitch_point(v);
    } else {
        unsigned shifts = f->shifts;
        if (shifts > 13) {
            remaining >>= (shifts - 13) & 31u;
            shifts = 13;
        }
        f->offset = f->target + f->lfo + ((remaining * f->change) >> shifts);
    }
    int value = clamp_pitch(base + f->offset);
    if (f->pitch != value) {
        f->pitch = value;
        uint32_t step = (uint32_t)la_exp[~value & 4095] << (value >> 12);
        v->osc.step = v->pcm ? step >> 9 : (step >> 9) << 1;
    }
    sustain_level(v, frames);
}

void la_voice_start(LaVoice *v, const LaWave *wave) {
    static const uint8_t decay[] = {124,64,48,32,20,12,8,4};
    LaOsc *o = &v->osc;
    start_amplitude(v);
    start_pitch(v, wave);
    if (wave) {
        /* Keep the wave descriptor out of the XIP working set during playback. */
        const uint16_t *pcm = la_pcm + wave->offset;
#if LA_XIP_STREAM
        pcm = la_pcm_cache_acquire(pcm, 2u << wave->length_shift);
#endif
        v->pcm = pcm;
        v->fixed_pitch = wave->flags & 1u;
        o->pcm.limit = 256u << wave->length_shift;
        o->pcm.loop = wave->flags >> 7;
        o->pcm.interpolate = !v->slave;
    } else {
        start_filter(v);
        const LaWG *wg = &v->param->wg;
        unsigned res = v->param->tvf.resonance + 1u;
        int width = la_width[wg->width] + (v->velocity - 64) * (wg->velocity - 7);
        o->synth.factor = 4096;
        o->synth.first_half = 1u << 19;
        o->synth.width = la_clamp(width - 128, 0, 127) << 6;
        o->synth.resonance = (32u - res) << 10;
        o->synth.decay = decay[res >> 2];
        o->synth.saw = wg->waveform & 1u;
    }
}

void la_voice_release(LaVoice *v, bool abort) {
    if (v->amp.phase == DEAD) return;
    if (abort) {
        ramp(&v->amp, 64, 255, RELEASE);
        return;
    }
    if (v->amp.phase < RELEASE) {
        int t = v->param->tva.time[4];
        ramp(&v->amp, 0, t ? -t : 1, RELEASE);
    }
    if (!v->pcm && v->filter.phase < RELEASE) {
        int t = v->param->tvf.time[4];
        ramp(&v->filter, 0, t ? -t : 1, RELEASE);
    }
    v->freq.phase = 5;
    v->freq.lfo = 0;
    v->freq.finish = v->freq.ticks >> 8;
}

/* Absorb steady-pitch ticks out-of-line so active-pitch voices keep full register budget. */
static __attribute__((noinline)) unsigned coalesce_pitch(LaVoice *v, int base, unsigned written,
                                                         unsigned frames, unsigned max_n) {
    LaPitch *f = &v->freq;
    LaOsc *o = &v->osc;
    unsigned run = f->count;
    if (f->offset != f->target + f->lfo) return run;
    if (f->pitch != clamp_pitch(base + f->offset)) return run;
    const LaTVA *a = &v->param->tva;
    bool sustain_check = v->amp.phase == SUSTAIN && a->env[3];
    if (sustain_check && (v->level_version != la.level_version ||
                          v->amp.target != v->level + a->env[3] ||
                          ((v->level + a->env[3]) << 18) != v->amp.value)) {
        return run;
    }
    if (v->pcm && !o->pcm.loop && (o->pcm.limit - o->position) <= max_n * o->step) return run;
    while (run < max_n) {
        if (sustain_check && frames - (written + run) <= 8) break;
        uint32_t next_ticks = (f->ticks + f->tick_step) & 0xFFFFFFu;
        if (f->phase != 6 && (int16_t)((next_ticks >> 8) - f->finish) >= 0) break;
        f->ticks = next_ticks;
        unsigned next_count = la_pitch_period(&f->jitter);
        f->tick_step = (250u * next_count) >> 4;
        run += next_count;
    }
    return run;
}

unsigned la_voice_output(LaVoice *v, int16_t *dst, unsigned frames) {
    LaOsc *o = &v->osc;
    LaPitch *f = &v->freq;
    int base = f->base;
    if (!v->fixed_pitch) base += la.tune;
    if (v->param->wg.bend) base += la.part[v->part].bend;
    unsigned written = 0;
    while (written < frames) {
        if (v->amp.phase == DEAD || (v->pcm && o->position == o->pcm.limit)) {
            v->ended = written + 1;
            break;
        }
        if (tick(&v->amp)) amp_interrupt(v);
        if (!f->count) pitch_tick(v, base, frames - written);
        /* The LA32 checks the slave after each tick and the master before it. */
        if (v->slave && v->amp.phase == DEAD) {
            v->ended = written + 1;
            break;
        }
        unsigned max_n = frames - written;
        if (max_n > v->amp.remaining) max_n = v->amp.remaining;
        if (!v->pcm) {
            if (tick(&v->filter)) filter_interrupt(v);
            if (max_n > v->filter.remaining) max_n = v->filter.remaining;
        }
        unsigned run = f->count;
        if (run < max_n && !f->change && f->phase != 0 && f->phase != 5) {
            run = coalesce_pitch(v, base, written, frames, max_n);
        }
        unsigned n = run < max_n ? run : max_n;
        o->attenuation = 67117056 - v->amp.value;
        o->attenuation_step = -v->amp.delta;
        if (v->pcm) {
            unsigned got = la_pcm_run(o, dst + written, n, v->pcm);
            if (got < n) {
                written += got;
                if (v->slave) {
                    v->ended = written + 1;
                    return written;
                }
                dst[written++] = 0;
                if (written < frames) v->ended = written + 1;
                return written;
            }
        } else {
            o->cutoff = v->base_cutoff + v->filter.value;
            o->cutoff_step = v->filter.delta;
            la_synth_run(o, dst + written, n);
            skip(&v->filter, n - 1);
        }
        skip(&v->amp, n - 1);
        f->count = run - n;
        written += n;
    }
    return written;
}

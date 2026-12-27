/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Scalar reference for the Thumb kernels. Based on Munt. See rp2040/roland/NOTICE.md. */
#include "bank.h"
#include "la32.h"

static int unlog(unsigned magnitude, unsigned negative) {
    if (magnitude >= 13u << 12) return 0;
    int x = la_exp[magnitude & 4095u] >> (magnitude >> 12);
    return negative ? -x : x;
}

static int pcm_value(uint16_t code, unsigned attenuation) {
    return unlog(((code & 32767u) << 1) + 40 + attenuation, code >> 15);
}

unsigned la_pcm_run(LaOsc *osc, int16_t *dst, unsigned count, const uint16_t *source) {
    unsigned pos = osc->position, limit = osc->pcm.limit;
    int attenuation = osc->attenuation;
    for (unsigned i = 0; i < count; ++i) {
        unsigned ix = pos >> 8;
        unsigned advance = pos + osc->step;
        if (advance >= limit && !osc->pcm.loop) {
            osc->position = limit;
            return i;
        }
        int sample = pcm_value(source[ix], attenuation >> 10);
        if (osc->pcm.interpolate) {
            int next = 0;
            if (ix + 1 < (limit >> 8)) next = pcm_value(source[ix + 1], attenuation >> 10);
            else if (osc->pcm.loop) next = pcm_value(source[0], attenuation >> 10);
            sample += ((next - sample) * (int)((pos >> 1) & 127u)) >> 7;
        }
        dst[i] = (int16_t)sample;
        attenuation += osc->attenuation_step;
        pos = advance >= limit ? advance - limit : advance;
    }
    osc->position = pos;
    return count;
}

static unsigned exp_up(unsigned x) {
    return (unsigned)la_exp[~x & 4095u] << (x >> 12);
}

void la_synth_run(LaOsc *osc, int16_t *dst, unsigned count) {
    int attenuation = osc->attenuation, cutoff = osc->cutoff;
    for (unsigned i = 0; i < count; ++i) {
        unsigned level = attenuation >> 10;
        unsigned cut = cutoff > (240 << 18) ? (240 << 18) : (unsigned)cutoff;
        unsigned position = (osc->position >> 8) * (osc->synth.factor >> 4);
        unsigned half = osc->synth.first_half;
        unsigned negative = position >= half;
        unsigned decay = osc->synth.decay + negative;
        if (negative) {
            position -= half;
            half = (osc->synth.factor << 8) - half;
        }
        unsigned window = 0, slope = 0;
        if (position < (1u << 18)) {
            slope = window = la_sin[position >> 9];
        } else if (position >= half - (1u << 18)) {
            slope = la_sin[(half - 1 - position) >> 9];
            window = slope * 2;
        }
        unsigned loss = cut < (128u << 18) ? ((128u << 18) - cut) >> 9 : 0;
        unsigned res_loss = cut < (128u << 18) ? 31743 + loss :
            cut < (144u << 18) ? la_sin[(cut - (128u << 18)) >> 13] : 0;
        if (osc->synth.saw) {
            unsigned cosine = osc->position + (1u << 18);
            level += la_sin[(cosine >> 9) & 1023u];
            negative ^= (cosine >> 19) & 1u;
        }
        int sample = unlog(level + loss + slope, negative);
        unsigned res = level + res_loss + osc->synth.resonance + window;
        res += ((position >> 4) * decay) >> 8;
        res += la_sin[(position >> 9) & 1023u];
        sample += unlog(res - 4096u, negative ^ ((position >> 19) & 1u));
        dst[i] = (int16_t)sample;

        /* A cutoff change affects attenuation now, but the waveform geometry one sample later. */
        unsigned eff = cut <= (128u << 18) ? 0 : (cut - (128u << 18)) >> 10;
        osc->synth.factor = exp_up(eff);
        osc->synth.first_half = eff > osc->synth.width ? exp_up(eff - osc->synth.width) << 7 : 1u << 19;
        osc->position = (osc->position + osc->step) & 0xFFFFFu;
        cutoff += osc->cutoff_step;
        attenuation += osc->attenuation_step;
    }
}

void la_ring(int16_t *master, const int16_t *slave, unsigned count, unsigned mixed) {
    for (unsigned i = 0; i < count; ++i) {
        int a = (int16_t)((uint16_t)master[i] << 2) >> 2;
        int b = (int16_t)((uint16_t)slave[i] << 2) >> 2;
        master[i] = (int16_t)((a * b >> 13) + (mixed ? master[i] : 0));
    }
}

static int16_t clip(int n) {
    return n > 65535 ? -1 : n < 0 ? 0 : (int16_t)n;
}

void la_allpass(int16_t *link, int16_t *delay, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        int old = delay[i];
        delay[i] = link[i] - (old >> 1);
        link[i] = old + (delay[i] >> 1);
    }
}

int la_comb(const LaComb *filter, const int16_t *link, int32_t *sum, unsigned count) {
    int last = filter->last;
    for (unsigned i = 0; i < count; ++i) {
        int left = filter->left[i], right = filter->right[i];
        int prior = (last * (int)filter->factor) >> 8;
        int echo = (filter->line[i] * (int)filter->feedback) >> 8;
        filter->line[i] = last = (int16_t)(prior - link[i] - echo);
        if (filter->stage != 2) {
            left += left >> 1;
            right += right >> 1;
        }
        sum[2 * i] = left + (filter->stage ? sum[2 * i] : 0);
        sum[2 * i + 1] = right + (filter->stage ? sum[2 * i + 1] : 0);
    }
    return last;
}

void la_mix(int16_t *stereo, const int16_t *mono, uint32_t pan, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        stereo[2*i] = clip((uint16_t)stereo[2*i] + ((mono[i] * (int16_t)pan) >> 13));
        stereo[2*i+1] = clip((uint16_t)stereo[2*i+1] + ((mono[i] * (int16_t)(pan >> 16)) >> 13));
    }
}

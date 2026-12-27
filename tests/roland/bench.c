/* RP2040 timing test. USB starts after the last measurement. */
#include <stdio.h>
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "roland.h"

typedef struct {
    uint32_t total_us, worst_us, late, hash;
} Metric;

/* This test sends complete events directly. Omit the 16 KiB SysEx buffer. */
void la_parser_reset(void) {}

static void render(Metric *m, unsigned blocks) {
    int16_t samples[LA_BLOCK * 2];
    for (unsigned block = 0; block < blocks; ++block) {
        uint32_t start = time_us_32();
        la_render(samples, LA_BLOCK);
        uint32_t elapsed = time_us_32() - start;
        m->total_us += elapsed;
        if (m->worst_us < elapsed) m->worst_us = elapsed;
        if (elapsed > 1000) ++m->late;
        for (unsigned i = 0; i < LA_BLOCK * 2; ++i) m->hash = m->hash * 31u + (uint16_t)samples[i];
    }
}

static void fill_partials(void) {
    unsigned notes = LA_PARTIALS / __builtin_popcount(la.tones[0].mask);
    for (unsigned i = 0; i < notes; ++i) la_message(0x91, 46 + i, 112);
}

#ifdef LA_SRAM_BENCH
enum { BLOCKS = 192, PCM_TEST = 255 };
static const uint8_t programs[] = {10, 26, 39, 47, 81, 85, 3, PCM_TEST};
static Metric results[LA_MODELS][count_of(programs)];
static uint8_t partials[LA_MODELS][count_of(programs)];

static void measure(unsigned model) {
    for (unsigned k = 0; k < count_of(programs); ++k) {
        watchdog_update();
        la_reset(model);
        la_message(0xC1, programs[k] == PCM_TEST ? 0 : programs[k], 0);
        if (programs[k] == PCM_TEST) {
            LaTimbre *t = &la.tones[0];
            t->structure[0] = 5;
            t->mask = 1;
            t->partial[0].wg.waveform = 0;
            t->partial[0].wg.pcm = 77;
        }
        fill_partials();
        /* The SRAM image contains only the first 16,384 PCM words. */
        for (unsigned i = 0; i < LA_PARTIALS; ++i) {
            const LaVoice *v = &la.voice[i];
            if (v->pcm && (v->pcm != la_pcm || v->osc.pcm.limit > (16384u << 8))) return;
        }
        partials[model][k] = LA_PARTIALS - la.free_count;
        render(&results[model][k], BLOCKS);
    }
}

static void report(void) {
    printf("LARAM %u %u %u\n", (unsigned)clock_get_hz(clk_sys), BLOCKS, (unsigned)(LA_MODELS * count_of(programs)));
    for (unsigned model = 0; model < LA_MODELS; ++model) {
        for (unsigned k = 0; k < count_of(programs); ++k) {
            const Metric *m = &results[model][k];
            printf("LA %u %u %u %u %u %u 0x%08x\n", model, programs[k], partials[model][k],
                   (unsigned)m->total_us, (unsigned)m->worst_us, (unsigned)m->late, (unsigned)m->hash);
        }
    }
}
#else
enum { PROGRAMS = 128, BLOCKS = 32 };
static Metric attacks[LA_MODELS], poly[LA_MODELS];

static void measure(unsigned model) {
    for (unsigned k = 0; k < PROGRAMS + LA_KEYS; ++k) {
        watchdog_update();
        la_reset(model);
        la.system.level = la.system.time = 0;
        if (k < PROGRAMS) {
            la_message(0xC1, k, 0);
            la_message(0x91, 60, 100);
        } else {
            la_message(0x99, k - PROGRAMS + 24, 100);
        }
        render(&attacks[model], 256 / LA_BLOCK);
        if (k >= PROGRAMS) continue;
        la_reset(model);
        la_message(0xC1, k, 0);
        fill_partials();
        render(&poly[model], BLOCKS);
    }
}

static void report(void) {
    printf("LAXIP %u %u %u\n", (unsigned)clock_get_hz(clk_sys), PROGRAMS + LA_KEYS, PROGRAMS * BLOCKS);
    for (unsigned model = 0; model < LA_MODELS; ++model) {
        const Metric *m = &poly[model];
        printf("XIP %u 0x%08x %u %u %u 0x%08x\n", model, (unsigned)attacks[model].hash,
               (unsigned)m->total_us, (unsigned)m->worst_us, (unsigned)m->late, (unsigned)m->hash);
    }
}
#endif

int main(void) {
    watchdog_enable(7000, false);
    la_worker_launch();
    for (unsigned model = 0; model < LA_MODELS; ++model) measure(model);

    stdio_init_all();
    uint32_t start = time_us_32();
    while (!stdio_usb_connected() && time_us_32() - start < 15000000u) {
        watchdog_update();
        sleep_ms(10);
    }
    sleep_ms(100);
    for (unsigned rep = 0; rep < 3 && stdio_usb_connected(); ++rep) {
        watchdog_update();
        report();
        printf("LAEND\n");
        stdio_flush();
        sleep_ms(350);
    }
#ifdef LA_SRAM_BENCH
    watchdog_reboot(0, 0, 20);
    for (;;) tight_loop_contents();
#else
    reset_usb_boot(0, 0);
#endif
}

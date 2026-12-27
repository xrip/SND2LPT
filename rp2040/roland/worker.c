/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "roland.h"

static void run(uint32_t jobs, unsigned frames) {
    if (frames == LA_MIX_TAIL) la_mix_tail(jobs);
    else la_generate(jobs, frames);
}

#if PICO_ON_DEVICE
#include "hardware/sync.h"
#include "pico/multicore.h"

static void worker(void) {
    for (;;) {
        uint32_t jobs = multicore_fifo_pop_blocking();
        unsigned frames = multicore_fifo_pop_blocking();
        __dmb();
        run(jobs, frames);
        __dmb();
        multicore_fifo_push_blocking(0);
    }
}

void la_worker_start(uint32_t jobs, unsigned frames) {
    __dmb();
    multicore_fifo_push_blocking(jobs);
    multicore_fifo_push_blocking(frames);
}

void la_worker_wait(void) {
    (void)multicore_fifo_pop_blocking();
    __dmb();
}

void la_worker_launch(void) {
    multicore_launch_core1(worker);
}
#else
/* Host comparisons run the same jobs synchronously. */
void la_worker_start(uint32_t jobs, unsigned frames) {
    run(jobs, frames);
}

void la_worker_wait(void) {}
#endif

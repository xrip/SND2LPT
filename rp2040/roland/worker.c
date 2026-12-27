/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "roland.h"

static void run(uint32_t arg, unsigned mode) {
    if (mode == LA_MIX_TAIL) la_mix_tail(arg);
    else if (mode <= LA_BLOCK) la_generate_pool(arg, mode);
    else la_reverb_comb_worker(mode - LA_BLOCK);
}

#if PICO_ON_DEVICE
#include <string.h>
#include "pico/multicore.h"
#if LA_XIP_STREAM
#include "hardware/dma.h"
#include "hardware/structs/xip_ctrl.h"
#endif

spin_lock_t *la_work_spinlock;

#if LA_XIP_STREAM
enum { LA_PCM_SLOTS = 12, LA_PCM_SLOT_WORDS = 1024, LA_PCM_SLOT_BYTES = 4096 };

static uint32_t pcm_pool[LA_PCM_SLOTS][LA_PCM_SLOT_WORDS];
static const uint16_t *cache_flash[LA_PCM_SLOTS];
static uint16_t cache_ready, cache_queued;
static uint8_t cache_cursor, cache_filling; /* cache_filling: 0 = idle, else 1 + slot. */
static bool cache_newly_ready;
bool la_pcm_active;

static bool is_flash_ptr(const void *ptr) {
    uintptr_t addr = (uintptr_t)ptr;
    return addr >= 0x10000000u && addr < 0x14000000u;
}

static __attribute__((optimize("Os"))) void drain_xip_fifo(void) {
    while (!(xip_ctrl_hw->stat & XIP_STAT_FIFO_EMPTY)) {
        (void)*(io_ro_32 *)XIP_AUX_BASE;
    }
}

static __attribute__((optimize("Os"))) void xip_stream_start(const uint16_t *flash_src, uint32_t *dst, unsigned words) {
    drain_xip_fifo();
    xip_ctrl_hw->stream_addr = (uint32_t)flash_src;
    xip_ctrl_hw->stream_ctr = words;
    dma_channel_transfer_to_buffer_now(LA_PCM_DMA, dst, words);
}

__attribute__((optimize("Os"))) void la_pcm_cache_reset(void) {
    if (cache_filling) {
        xip_ctrl_hw->stream_ctr = 0;
        dma_channel_abort(LA_PCM_DMA);
        drain_xip_fifo();
    }
    cache_filling = 0;
    cache_ready = 0;
    cache_queued = 0;
    cache_newly_ready = false;
    cache_cursor = 0;
    la_pcm_active = false;
    memset(cache_flash, 0, sizeof cache_flash);
}

/* Called on Core 0 while Core 1 is idle. */
__attribute__((optimize("Os"))) void la_pcm_cache_kick(void) {
    if (cache_filling) {
        if (dma_channel_is_busy(LA_PCM_DMA)) return;
        cache_ready |= (uint16_t)(1u << (cache_filling - 1u));
        cache_filling = 0;
        cache_newly_ready = true;
    }
    if (cache_queued) {
        unsigned slot = la_first(cache_queued);
        cache_queued &= (uint16_t)(cache_queued - 1u);
        cache_filling = (uint8_t)(slot + 1u);
        xip_stream_start(cache_flash[slot], pcm_pool[slot], LA_PCM_SLOT_WORDS);
    }
    la_pcm_active = cache_filling || cache_queued || cache_newly_ready;
}

static __attribute__((optimize("Os"))) bool slot_in_use(unsigned slot) {
    const uint16_t *sram = (const uint16_t *)pcm_pool[slot];
    for (uint32_t m = la.jobs; m; m &= m - 1u) {
        unsigned i = la_first(m);
        if (la.voice[i].pcm == sram) return true;
        unsigned pair = la.voice[i].pair;
        if (pair != LA_NONE && la.voice[pair].pcm == sram) return true;
    }
    return false;
}

/* Cache 4 KiB flash waves in SRAM via background XIP_STREAM DMA. */
__attribute__((optimize("Os"))) const uint16_t *la_pcm_cache_acquire(const uint16_t *flash, unsigned bytes) {
    if (bytes != LA_PCM_SLOT_BYTES || !is_flash_ptr(flash) || ((uintptr_t)flash & 3u)) return flash;
    if (la_pcm_active) la_pcm_cache_kick();

    for (unsigned i = 0; i < LA_PCM_SLOTS; ++i) {
        if (cache_flash[i] == flash) {
            return (cache_ready & (1u << i)) ? (const uint16_t *)pcm_pool[i] : flash;
        }
    }
    for (unsigned k = 0; k < LA_PCM_SLOTS; ++k) {
        unsigned slot = (cache_cursor + k) % LA_PCM_SLOTS;
        uint16_t bit = (uint16_t)(1u << slot);
        if (slot + 1u == cache_filling || (cache_queued & bit)) continue;
        if (cache_flash[slot] && slot_in_use(slot)) continue;
        cache_cursor = (uint8_t)((slot + 1u) % LA_PCM_SLOTS);
        cache_flash[slot] = flash;
        cache_ready &= (uint16_t)~bit;
        cache_queued |= bit;
        la_pcm_active = true;
        la_pcm_cache_kick();
        break;
    }
    return flash;
}

static __attribute__((optimize("Os"))) void bind_voice(LaVoice *v) {
    if (!is_flash_ptr(v->pcm)) return;
    for (uint32_t m = cache_ready; m; m &= m - 1u) {
        unsigned i = la_first(m);
        if (cache_flash[i] == v->pcm) {
            v->pcm = (const uint16_t *)pcm_pool[i];
            return;
        }
    }
}

/* Called on Core 0 at block start while Core 1 is idle. */
__attribute__((optimize("Os"))) void la_pcm_cache_bind(void) {
    if (cache_filling || cache_queued) la_pcm_cache_kick();
    if (!cache_newly_ready) return;
    cache_newly_ready = false;
    la_pcm_active = cache_filling || cache_queued;
    for (uint32_t m = la.jobs; m; m &= m - 1u) {
        unsigned i = la_first(m);
        bind_voice(&la.voice[i]);
        unsigned pair = la.voice[i].pair;
        if (pair != LA_NONE) bind_voice(&la.voice[pair]);
    }
}
#endif

static void worker(void) {
    for (;;) {
        uint32_t arg = multicore_fifo_pop_blocking();
        unsigned mode = multicore_fifo_pop_blocking();
        __dmb();
        run(arg, mode);
        __dmb();
        multicore_fifo_push_blocking(0);
    }
}

void la_worker_start(uint32_t arg, unsigned mode) {
    __dmb();
    multicore_fifo_push_blocking(arg);
    multicore_fifo_push_blocking(mode);
}

void la_worker_wait(void) {
    (void)multicore_fifo_pop_blocking();
    __dmb();
}

void la_worker_launch(void) {
    la_work_spinlock = spin_lock_instance(spin_lock_claim_unused(true));
#if LA_XIP_STREAM
    dma_channel_claim(LA_PCM_DMA);
    dma_channel_config c = dma_channel_get_default_config(LA_PCM_DMA);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_dreq(&c, DREQ_XIP_STREAM);
    dma_channel_configure(LA_PCM_DMA, &c, pcm_pool[0], (const volatile void *)XIP_AUX_BASE, 0, false);
#endif
    multicore_launch_core1(worker);
}
#else
/* Host comparisons run the same jobs synchronously. */
void la_worker_start(uint32_t arg, unsigned mode) {
    run(arg, mode);
}

void la_worker_wait(void) {}
#endif

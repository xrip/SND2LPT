/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <string.h>
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/timer.h"
#if SND2LPT_RP2040_PWM
#include "hardware/pwm.h"
#endif
#include "rp2040_hal.h"
#include "rp2040_lpt_flash.h"
#include "snd2lpt.pio.h"

static inline uint8_t lpt_read_data(void) { return (uint8_t)lpt_levels(); }
static inline uint32_t lpt_read_strobe(void) { return lpt_levels() & LPT_STROBE; }
static inline void lpt_set_ack(uint32_t high) { gpio_put(PIN_LPT_ACK, high); }
#include "../common/lpt_reply.h"

#ifdef SND2LPT_ROLAND
#include "roland/bank.h"
#include "roland/la32.h"
#define AUDIO_RATE (LA_RATE * ROLAND_REPEAT)
#define AUDIO_RING_BITS (SND2LPT_RP2040_PWM ? 12u : 10u)
#else
#define AUDIO_RATE SND2LPT_PWM_CARRIER_HZ
#define AUDIO_RING_BITS   10u /* Bytes, for the DMA address wrap. */
#endif
/* I2S uses 64 cycles per frame. The clock divider has eight fractional bits. */
#define AUDIO_DIV256 ((SYS_CLK_HZ * 4u) / AUDIO_RATE)
_Static_assert((SYS_CLK_HZ * 4u) % AUDIO_RATE == 0u, "Audio rate must be exact");

#define AUDIO_RING_FRAMES ((1u << AUDIO_RING_BITS) / sizeof(uint32_t))
#define AUDIO_RING_MASK   (AUDIO_RING_FRAMES - 1u)
#define AUDIO_LEAD_FRAMES (AUDIO_RING_FRAMES / 4u)

#if SND2LPT_RP2040_PWM
/* At 250 MHz, divide by 1.25 to keep the 160 kHz carrier and 1,250 duty levels. */
enum {
    PWM_DIV16 = SYS_CLK_HZ == 250000000 ? 20 : 16,
    PWM_LEVELS = (SYS_CLK_HZ * 16ull) / (PWM_DIV16 * AUDIO_RATE)
};
#define PWM_WRAP    (PWM_LEVELS - 1u)
#define PWM_MID     (PWM_LEVELS / 2u)
#define PWM_SILENCE ((PWM_MID << 16) | PWM_MID)
_Static_assert(SYS_CLK_HZ * 16ull == PWM_LEVELS * PWM_DIV16 * (uint64_t)AUDIO_RATE, "PWM rate must be exact");
_Static_assert(PWM_LEVELS <= 65535u, "The PWM period must fit in 16 bits");
#endif

static uint32_t g_audio[AUDIO_RING_FRAMES] __attribute__((aligned(1u << AUDIO_RING_BITS)));
static uint32_t g_audio_head;
static int32_t  g_dc_l;
static int32_t  g_dc_r;

enum { AUDIO_DMA = 0, MIDI_DMA = 2 };

static uint32_t audio_tail(void) {
    /* The idle channel points at the ring start, so the sum gives the active position. */
    uint32_t sum = dma_hw->ch[AUDIO_DMA].read_addr + dma_hw->ch[AUDIO_DMA + 1].read_addr;
    return (sum / sizeof(uint32_t)) & AUDIO_RING_MASK;
}

uint32_t audio_space(void) {
#ifdef SND2LPT_ROLAND
    /* A half-empty ring distinguishes a missed deadline from a full ring. */
    uint32_t queued = (g_audio_head - audio_tail()) & AUDIO_RING_MASK;
    if (queued > AUDIO_RING_FRAMES / 2u) {
        audio_reset();
        return 0u;
    }
    return AUDIO_RING_FRAMES / 2u - queued;
#else
    return (audio_tail() - g_audio_head - 1u) & AUDIO_RING_MASK;
#endif
}

static void audio_fill_silence(void) {
#if SND2LPT_RP2040_PWM
    for (uint32_t i = 0u; i < AUDIO_RING_FRAMES; ++i) {
        g_audio[i] = PWM_SILENCE;
    }
#else
    memset(g_audio, 0, sizeof(g_audio));
#endif
}

void audio_reset(void) {
    g_dc_l = 0;
    g_dc_r = 0;
    audio_fill_silence();
    g_audio_head = (audio_tail() + AUDIO_LEAD_FRAMES) & AUDIO_RING_MASK;
}

/* The GY-PCM5102 board has no DC-blocking capacitors on its jack output. */
static int32_t dc_block(int32_t *dc, int32_t x) {
    int32_t y = x - (*dc >> 12);
    *dc += y;
    if (y > INT16_MAX) { y = INT16_MAX; }
    if (y < INT16_MIN) { y = INT16_MIN; }
    return y;
}

#if SND2LPT_RP2040_PWM
static uint32_t pwm_sample(int32_t s) {
    return ((uint32_t)(s + 32768) * PWM_LEVELS) >> 16;
}
#endif

void audio_put(int32_t left, int32_t right, uint32_t repeat) {
    int32_t l = dc_block(&g_dc_l, left);
    int32_t r = dc_block(&g_dc_r, right);
#if SND2LPT_RP2040_PWM
    uint32_t frame = (pwm_sample(r) << 16) | pwm_sample(l);
#else
    uint32_t frame = ((uint32_t)(uint16_t)l << 16) | (uint16_t)r;
#endif
    while (repeat--) {
        g_audio[g_audio_head] = frame;
        g_audio_head = (g_audio_head + 1u) & AUDIO_RING_MASK;
    }
}

#ifdef SND2LPT_ROLAND
void audio_write_block(const int16_t *stereo) {
    for (unsigned i = 0; i < LA_BLOCK; ++i) {
        audio_put(stereo[2 * i], stereo[2 * i + 1], ROLAND_REPEAT);
    }
}
#endif

static void output_low(uint32_t pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
}

/* Pairs of DMA channels restart each other. */
static void dma_ring(unsigned first, uint dreq, volatile void *dst, const volatile void *src,
                     unsigned bits, unsigned count) {
    bool receive = first == MIDI_DMA;
    for (unsigned ch = first; ch < first + 2; ++ch) {
        dma_channel_claim(ch);
        dma_channel_config d = dma_channel_get_default_config(ch);
        channel_config_set_dreq(&d, dreq);
        channel_config_set_ring(&d, receive, bits);
        channel_config_set_read_increment(&d, !receive);
        channel_config_set_write_increment(&d, receive);
        channel_config_set_transfer_data_size(&d, receive ? DMA_SIZE_16 : DMA_SIZE_32);
        channel_config_set_chain_to(&d, ch ^ 1u);
        dma_channel_configure(ch, &d, dst, src, count, false);
    }
    dma_channel_start(first);
}

static void audio_dma_start(uint dreq, volatile void *dst) {
    dma_ring(AUDIO_DMA, dreq, dst, g_audio, AUDIO_RING_BITS, AUDIO_RING_FRAMES);
}

#ifdef SND2LPT_ROLAND
const volatile uint16_t *midi_fifo;

/* A wrap of the 16-bit count spans four rings. This distinguishes full from empty. */
uint16_t midi_head(void) {
    uint32_t left = dma_hw->ch[MIDI_DMA].transfer_count + dma_hw->ch[MIDI_DMA + 1].transfer_count;
    return (uint16_t)(0u - left);
}
#endif

static void audio_init(void) {
#ifndef SND2LPT_ROLAND
    uint sample_offset = pio_add_program(AUDIO_PIO, &lpt_sample_program);
    pio_sm_config sample = lpt_sample_program_get_default_config(sample_offset);
    sm_config_set_in_pin_base(&sample, PIN_LPT_D0);
    sm_config_set_clkdiv_int_frac8(&sample, AUDIO_DIV256 >> 8, AUDIO_DIV256 & 255u);
    pio_sm_init(AUDIO_PIO, SM_SAMPLE, sample_offset, &sample);
#endif

#if SND2LPT_RP2040_PWM
    audio_fill_silence();
    uint slice = pwm_gpio_to_slice_num(PIN_PWM_L);
    gpio_set_function(PIN_PWM_L, GPIO_FUNC_PWM);
    gpio_set_function(PIN_PWM_R, GPIO_FUNC_PWM);
    pwm_config pc = pwm_get_default_config();
    pwm_config_set_clkdiv_int_frac4(&pc, PWM_DIV16 >> 4, PWM_DIV16 & 15u);
    pwm_config_set_wrap(&pc, PWM_WRAP);
    pwm_init(slice, &pc, false);
    pwm_hw->slice[slice].cc = PWM_SILENCE;

    audio_dma_start(pwm_get_dreq(slice), &pwm_hw->slice[slice].cc);
#ifndef SND2LPT_ROLAND
    pio_sm_set_enabled(AUDIO_PIO, SM_SAMPLE, true);
#endif
    pwm_set_enabled(slice, true);
#else
    uint offset = pio_add_program(AUDIO_PIO, &i2s_out_program);
    pio_sm_config c = i2s_out_program_get_default_config(offset);
    sm_config_set_out_pin_base(&c, PIN_I2S_DATA);
    sm_config_set_sideset_pin_base(&c, PIN_I2S_BCLK);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_DIV256 >> 8, AUDIO_DIV256 & 255u);
    pio_sm_init(AUDIO_PIO, SM_I2S, offset + i2s_out_offset_entry, &c);
    pio_sm_set_consecutive_pindirs(AUDIO_PIO, SM_I2S, PIN_I2S_DATA, 3u, true);
    for (uint32_t pin = PIN_I2S_DATA; pin <= PIN_I2S_LRCLK; ++pin) {
        pio_gpio_init(AUDIO_PIO, pin);
    }

    audio_dma_start(pio_get_dreq(AUDIO_PIO, SM_I2S, true), &AUDIO_PIO->txf[SM_I2S]);
#ifdef SND2LPT_ROLAND
    pio_sm_set_enabled(AUDIO_PIO, SM_I2S, true);
#else
    pio_enable_sm_mask_in_sync(AUDIO_PIO, (1u << SM_I2S) | (1u << SM_SAMPLE));
#endif
#endif
}

#ifndef SND2LPT_ROLAND
static void mirror_init(uint offset, uint32_t sm, uint32_t from, uint32_t to) {
    pio_sm_config c = lpt_mirror_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, from);
    sm_config_set_out_pin_base(&c, to);
    pio_sm_init(LPT_PIO, sm, offset, &c);
    pio_sm_set_consecutive_pindirs(LPT_PIO, sm, to, 1u, true);
}
#endif

static void lpt_init(void) {
    gpio_init_mask(LPT_LEVELS << PIN_LPT_D0);
    /* The control lines must idle high when the cable is not connected. */
    for (uint32_t pin = PIN_LPT_STROBE; pin <= PIN_LPT_SELIN; ++pin) {
        gpio_pull_up(pin);
    }
    for (uint32_t pin = PIN_LPT_ERROR; pin <= PIN_LPT_SELECT; ++pin) {
        output_low(pin);
    }

#ifdef SND2LPT_ROLAND
    _Static_assert(PIN_LPT_INIT - PIN_LPT_D0 == 10, "lpt_midi input offset");
    uint offset = pio_add_program(LPT_PIO, &lpt_midi_program);
    pio_sm_config c = lpt_midi_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, PIN_LPT_D0);
    pio_sm_init(LPT_PIO, SM_CAPTURE, offset, &c);
    /* Any 64 KiB staging buffer contains an aligned 32 KiB DMA ring. */
    const uintptr_t mask = (1u << MIDI_RING_BITS) - 1u;
    _Static_assert(sizeof lpt_input >= (2u << MIDI_RING_BITS), "Room for DMA alignment");
    uint16_t *ring = (uint16_t *)(((uintptr_t)lpt_input.words + mask) & ~mask);
    midi_fifo = ring;
    dma_ring(MIDI_DMA, pio_get_dreq(LPT_PIO, SM_CAPTURE, false), ring, &LPT_PIO->rxf[SM_CAPTURE],
             MIDI_RING_BITS, 1u << 16);
    pio_sm_set_enabled(LPT_PIO, SM_CAPTURE, true);
#else
    pio_set_irq0_source_enabled(LPT_PIO, pis_sm0_rx_fifo_not_empty, true);
    uint offset = pio_add_program(LPT_PIO, &lpt_capture_program);
    pio_sm_config c = lpt_capture_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, PIN_LPT_D0);
    pio_sm_init(LPT_PIO, SM_CAPTURE, offset, &c);

    offset = pio_add_program(LPT_PIO, &lpt_ack_pulse_program);
    c = lpt_ack_pulse_program_get_default_config(offset);
    sm_config_set_sideset_pin_base(&c, PIN_LPT_ACK);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_DIV256 >> 8, 0u); /* 48 cycles = 7.8 us. */
    pio_sm_init(LPT_PIO, SM_ACK, offset, &c);
    pio_sm_set_consecutive_pindirs(LPT_PIO, SM_ACK, PIN_LPT_ACK, 1u, true);

    offset = pio_add_program(LPT_PIO, &lpt_mirror_program);
    mirror_init(offset, SM_BUSY_MIRROR, PIN_LPT_D7, PIN_LPT_BUSY);
    mirror_init(offset, SM_PE_MIRROR, PIN_LPT_SELIN, PIN_LPT_PE);

    pio_enable_sm_mask_in_sync(LPT_PIO, (1u << SM_CAPTURE) | (1u << SM_ACK) |
                                        (1u << SM_BUSY_MIRROR) | (1u << SM_PE_MIRROR));
#endif
}

/* PIO drives the handshake line of these modes. Software drives the other status lines. */
void lpt_route_status(vox_dev_id_t dev) {
    gpio_put_masked((1u << PIN_LPT_ACK) | (1u << PIN_LPT_BUSY) | (1u << PIN_LPT_PE), 0u);
    gpio_set_function(PIN_LPT_ACK, dev == VOX_DEV_TANDY ? LPT_PIO_FUNC : GPIO_FUNC_SIO);
    gpio_set_function(PIN_LPT_BUSY, dev == VOX_DEV_STEREO ? LPT_PIO_FUNC : GPIO_FUNC_SIO);
    gpio_set_function(PIN_LPT_PE, dev == VOX_DEV_FTL ? LPT_PIO_FUNC : GPIO_FUNC_SIO);
}

enum { ECHO_TIMEOUT_US = 600000u };

/* SND2LPT DIAG: after 8 ms of quiet, any input change clocks out the previous levels.
 * Toggling the whole bus avoids dependence on one correctly wired clock pin. */
static void lpt_echo(void) {
    uint32_t previous = lpt_levels(), sample = 0u, bit = 16u;
    uint32_t start = time_us_32(), last_change = start;
    while (time_us_32() - start < ECHO_TIMEOUT_US) {
        if (lpt_levels() == previous) { continue; }
        /* Allow skew between wires on a parallel transition. */
        busy_wait_us_32(2u);
        uint32_t levels = lpt_levels();
        if (levels == previous) { continue; }
        uint32_t now = time_us_32();
        if (now - last_change >= 8000u) {
            sample = previous;
            bit = 0u;
        }
        last_change = now;
        previous = levels;
        if (bit < 16u) {
            gpio_put(PIN_LPT_ACK, ((sample | 0xA000u) >> bit) & 1u);
            gpio_put(PIN_LPT_BUSY, ((sample | 0x3000u) >> bit) & 1u);
            gpio_put(PIN_LPT_PE, ((sample | 0x5000u) >> bit) & 1u);
            gpio_put(PIN_LPT_SELECT, ((sample | 0x6000u) >> bit) & 1u);
            gpio_put(PIN_LPT_ERROR, ((sample | 0x9000u) >> bit) & 1u);
            if (++bit == 16u) { start = now; }
        }
    }
    gpio_put(PIN_LPT_SELECT, false);
    gpio_put(PIN_LPT_ERROR, false);
}

/* DOS mode command: STROBE=1, AUTOFEED=0, INIT=1, SELIN=0 for at least 50 us. */
static bool mode_command_active(uint32_t levels) {
    return (levels & LPT_CONTROL) == (LPT_STROBE | LPT_INIT);
}

uint32_t lpt_poll_mode(uint32_t current) {
    static bool handled;
    uint32_t levels = lpt_levels();
    if (!(levels & LPT_STROBE)) { handled = false; }
    if (handled || !mode_command_active(levels)) { return UINT32_MAX; }
    busy_wait_us_32(50u);
    levels = lpt_levels();
    if (!mode_command_active(levels)) { return UINT32_MAX; }
    handled = true;

    uint8_t cmd = (uint8_t)levels;
    if (lpt_feature_request(cmd)) {
#ifdef SND2LPT_ROLAND
        unsigned modes = la_bank_tag == LA_BANK_TAG ? (1u << VOX_DEV_MT32) | (1u << VOX_DEV_CM32L) : 0u;
#else
        unsigned modes = (1u << VOX_DEV_COUNT) - 1u;
#ifdef SND2LPT_MIDI_GM
        extern bool gm_bank_ready(void);
        if (!gm_bank_ready()) modes &= ~(1u << VOX_DEV_MIDI);
#endif
#endif
        if (current == VOX_DEV_TANDY) gpio_set_function(PIN_LPT_ACK, GPIO_FUNC_SIO);
        lpt_reply(S2L_FEATURES(S2L_MODE_BITS, modes));
        lpt_set_ack(0);
        if (current == VOX_DEV_TANDY) gpio_set_function(PIN_LPT_ACK, LPT_PIO_FUNC);
        handled = lpt_read_strobe() != 0;
        return UINT32_MAX;
    }
    if (lpt_echo_request(cmd) || cmd == 0xEDu) {
        /* Stop capture before VOXF reuses the DMA buffer. Both cores are between blocks. */
        irq_set_enabled(LPT_PIO_IRQ, false);
        pio_sm_set_enabled(LPT_PIO, SM_CAPTURE, false);
        lpt_route_status(VOX_DEV_COVOX);
        audio_reset();
        if (cmd == 0xEDu) {
#ifdef SND2LPT_ROLAND
            extern void la_pcm_cache_reset(void);
            la_pcm_cache_reset();
#endif
            lpt_flash();
        } else { lpt_echo(); }
        pio_sm_clear_fifos(LPT_PIO, SM_CAPTURE);
        pio_sm_set_enabled(LPT_PIO, SM_CAPTURE, true);
        handled = (lpt_levels() & LPT_STROBE) != 0u;
        return current;
    }
    if (cmd < 0xC4u || __builtin_parity(cmd)) { return UINT32_MAX; }
    return (cmd - 0xC4u) >> 1;
}

void vox_hal_init(void) {
    lpt_init();
    audio_init();
}

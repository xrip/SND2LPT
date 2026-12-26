/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <string.h>
#include "hardware/clocks.h"
#include "hardware/dma.h"
#if SND2LPT_RP2040_PWM
#include "hardware/pwm.h"
#endif
#include "py32_config.h"
#include "rp2040_hal.h"
#include "snd2lpt.pio.h"

/* Both AUDIO_PIO programs take 64 cycles per frame, so capture and playback cannot drift. */
#define AUDIO_CYCLES_HZ (SND2LPT_PWM_CARRIER_HZ * 64u)
#define AUDIO_CLKDIV    (SYS_CLK_HZ / AUDIO_CYCLES_HZ)
_Static_assert(SYS_CLK_HZ % AUDIO_CYCLES_HZ == 0u, "The audio clock needs an integer divider");

#define AUDIO_RING_BITS   10u /* Bytes, for the DMA address wrap. */
#define AUDIO_RING_FRAMES ((1u << AUDIO_RING_BITS) / sizeof(uint32_t))
#define AUDIO_RING_MASK   (AUDIO_RING_FRAMES - 1u)
#define AUDIO_LEAD_FRAMES 64u

#if SND2LPT_RP2040_PWM
#define PWM_LEVELS  (SYS_CLK_HZ / SND2LPT_PWM_CARRIER_HZ)
#define PWM_WRAP    (PWM_LEVELS - 1u)
#define PWM_MID     (PWM_LEVELS / 2u)
#define PWM_SILENCE ((PWM_MID << 16) | PWM_MID)
_Static_assert(SYS_CLK_HZ % SND2LPT_PWM_CARRIER_HZ == 0u, "The PWM carrier needs an integer period");
_Static_assert(PWM_LEVELS <= 65535u, "The PWM period must fit in 16 bits");
#endif

static uint32_t g_audio[AUDIO_RING_FRAMES] __attribute__((aligned(1u << AUDIO_RING_BITS)));
static uint32_t g_audio_head;
static int32_t  g_dc_l;
static int32_t  g_dc_r;

static uint32_t audio_tail(void) {
    /* The idle channel points at the ring start, so the sum gives the active position. */
    uint32_t sum = dma_hw->ch[0].read_addr + dma_hw->ch[1].read_addr;
    return (sum / sizeof(uint32_t)) & AUDIO_RING_MASK;
}

uint32_t audio_space(void) {
    return (audio_tail() - g_audio_head - 1u) & AUDIO_RING_MASK;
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

static void output_low(uint32_t pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
}

static void audio_dma_start(uint dreq, volatile void *dst) {
    /* Two channels restart each other, so playback never stops. */
    for (uint32_t ch = 0u; ch < 2u; ++ch) {
        dma_channel_claim(ch);
        dma_channel_config d = dma_channel_get_default_config(ch);
        channel_config_set_dreq(&d, dreq);
        channel_config_set_ring(&d, false, AUDIO_RING_BITS);
        channel_config_set_chain_to(&d, ch ^ 1u);
        dma_channel_configure(ch, &d, dst, g_audio, AUDIO_RING_FRAMES, false);
    }
    dma_channel_start(0u);
}

static void audio_init(void) {
    uint offset = pio_add_program(AUDIO_PIO, &lpt_sample_program);
    pio_sm_config c = lpt_sample_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, PIN_LPT_D0);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_CLKDIV, 0u);
    pio_sm_init(AUDIO_PIO, SM_SAMPLE, offset, &c);

#if SND2LPT_RP2040_PWM
    audio_fill_silence();
    uint slice = pwm_gpio_to_slice_num(PIN_PWM_L);
    gpio_set_function(PIN_PWM_L, GPIO_FUNC_PWM);
    gpio_set_function(PIN_PWM_R, GPIO_FUNC_PWM);
    pwm_config pc = pwm_get_default_config();
    pwm_config_set_wrap(&pc, PWM_WRAP);
    pwm_init(slice, &pc, false);
    pwm_hw->slice[slice].cc = PWM_SILENCE;

    audio_dma_start(pwm_get_dreq(slice), &pwm_hw->slice[slice].cc);
    pio_sm_set_enabled(AUDIO_PIO, SM_SAMPLE, true);
    pwm_set_enabled(slice, true);
#else
    offset = pio_add_program(AUDIO_PIO, &i2s_out_program);
    c = i2s_out_program_get_default_config(offset);
    sm_config_set_out_pin_base(&c, PIN_I2S_DATA);
    sm_config_set_sideset_pin_base(&c, PIN_I2S_BCLK);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_CLKDIV, 0u);
    pio_sm_init(AUDIO_PIO, SM_I2S, offset + i2s_out_offset_entry, &c);
    pio_sm_set_consecutive_pindirs(AUDIO_PIO, SM_I2S, PIN_I2S_DATA, 3u, true);
    for (uint32_t pin = PIN_I2S_DATA; pin <= PIN_I2S_LRCLK; ++pin) {
        pio_gpio_init(AUDIO_PIO, pin);
    }

    audio_dma_start(pio_get_dreq(AUDIO_PIO, SM_I2S, true), &AUDIO_PIO->txf[SM_I2S]);
    pio_enable_sm_mask_in_sync(AUDIO_PIO, (1u << SM_I2S) | (1u << SM_SAMPLE));

    output_low(PIN_UNMUTE);
    gpio_put(PIN_UNMUTE, true);
#endif
}

static void mirror_init(uint offset, uint32_t sm, uint32_t from, uint32_t to) {
    pio_sm_config c = lpt_mirror_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, from);
    sm_config_set_out_pin_base(&c, to);
    pio_sm_init(LPT_PIO, sm, offset, &c);
    pio_sm_set_consecutive_pindirs(LPT_PIO, sm, to, 1u, true);
}

static void lpt_init(void) {
    gpio_init_mask(LPT_LEVELS << PIN_LPT_D0);
    /* The control lines must idle high when the cable is not connected. */
    for (uint32_t pin = PIN_LPT_STROBE; pin <= PIN_LPT_SELIN; ++pin) {
        gpio_pull_up(pin);
    }
    output_low(PIN_LPT_DIR);
    for (uint32_t pin = PIN_LPT_ERROR; pin <= PIN_LPT_SELECT; ++pin) {
        output_low(pin);
    }

    uint offset = pio_add_program(LPT_PIO, &lpt_capture_program);
    pio_sm_config c = lpt_capture_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, PIN_LPT_D0);
    pio_sm_init(LPT_PIO, SM_CAPTURE, offset, &c);

    offset = pio_add_program(LPT_PIO, &lpt_ack_pulse_program);
    c = lpt_ack_pulse_program_get_default_config(offset);
    sm_config_set_sideset_pin_base(&c, PIN_LPT_ACK);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_CLKDIV, 0u); /* 48 cycles = 7.8 us. */
    pio_sm_init(LPT_PIO, SM_ACK, offset, &c);
    pio_sm_set_consecutive_pindirs(LPT_PIO, SM_ACK, PIN_LPT_ACK, 1u, true);

    offset = pio_add_program(LPT_PIO, &lpt_mirror_program);
    mirror_init(offset, SM_BUSY_MIRROR, PIN_LPT_D7, PIN_LPT_BUSY);
    mirror_init(offset, SM_PE_MIRROR, PIN_LPT_SELIN, PIN_LPT_PE);

    pio_set_irq0_source_enabled(LPT_PIO, pis_sm0_rx_fifo_not_empty, true);
    pio_enable_sm_mask_in_sync(LPT_PIO, (1u << SM_CAPTURE) | (1u << SM_ACK) |
                                        (1u << SM_BUSY_MIRROR) | (1u << SM_PE_MIRROR));
}

void vox_hal_init(void) {
    lpt_init();
    audio_init();
}

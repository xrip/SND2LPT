/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <string.h>
#include "hardware/clocks.h"
#include "hardware/dma.h"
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

void audio_reset(void) {
    memset(g_audio, 0, sizeof(g_audio));
    g_audio_head = (audio_tail() + AUDIO_LEAD_FRAMES) & AUDIO_RING_MASK;
}

/* The PY32 board removes DC with output capacitors. An I2S DAC can pass it to the jack. */
static uint32_t dc_block(int32_t *dc, int32_t x) {
    int32_t y = x - (*dc >> 12);
    *dc += y;
    if (y > INT16_MAX) { y = INT16_MAX; }
    if (y < INT16_MIN) { y = INT16_MIN; }
    return (uint16_t)y;
}

void audio_put(int32_t left, int32_t right, uint32_t repeat) {
    uint32_t frame = (dc_block(&g_dc_l, left) << 16) | dc_block(&g_dc_r, right);
    while (repeat--) {
        g_audio[g_audio_head] = frame;
        g_audio_head = (g_audio_head + 1u) & AUDIO_RING_MASK;
    }
}

static void output_low(uint32_t pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
}

static void audio_init(void) {
    uint offset = pio_add_program(AUDIO_PIO, &i2s_out_program);
    pio_sm_config c = i2s_out_program_get_default_config(offset);
    sm_config_set_out_pin_base(&c, PIN_I2S_DATA);
    sm_config_set_sideset_pin_base(&c, PIN_I2S_BCLK);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_CLKDIV, 0u);
    pio_sm_init(AUDIO_PIO, SM_I2S, offset + i2s_out_offset_entry, &c);
    pio_sm_set_consecutive_pindirs(AUDIO_PIO, SM_I2S, PIN_I2S_DATA, 3u, true);
    for (uint32_t pin = PIN_I2S_DATA; pin <= PIN_I2S_LRCLK; ++pin) {
        pio_gpio_init(AUDIO_PIO, pin);
    }

    offset = pio_add_program(AUDIO_PIO, &lpt_sample_program);
    c = lpt_sample_program_get_default_config(offset);
    sm_config_set_in_pin_base(&c, PIN_LPT_D0);
    sm_config_set_clkdiv_int_frac8(&c, AUDIO_CLKDIV, 0u);
    pio_sm_init(AUDIO_PIO, SM_SAMPLE, offset, &c);

    /* Two channels restart each other, so playback never ends. */
    for (uint32_t ch = 0u; ch < 2u; ++ch) {
        dma_channel_claim(ch);
        dma_channel_config d = dma_channel_get_default_config(ch);
        channel_config_set_dreq(&d, pio_get_dreq(AUDIO_PIO, SM_I2S, true));
        channel_config_set_ring(&d, false, AUDIO_RING_BITS);
        channel_config_set_chain_to(&d, ch ^ 1u);
        dma_channel_configure(ch, &d, &AUDIO_PIO->txf[SM_I2S], g_audio, AUDIO_RING_FRAMES, false);
    }
    dma_channel_start(0u);
    pio_enable_sm_mask_in_sync(AUDIO_PIO, (1u << SM_I2S) | (1u << SM_SAMPLE));

    output_low(PIN_UNMUTE);
    gpio_put(PIN_UNMUTE, true);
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
    gpio_init(PIN_MODE_BUTTON);
    gpio_pull_up(PIN_MODE_BUTTON);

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

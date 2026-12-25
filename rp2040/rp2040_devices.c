/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stdbool.h>
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "py32_config.h"
#include "rp2040_devices.h"
#include "rp2040_hal.h"
#include "rp2040_lpt_flash.h"
#include "square_synth.h"
#include "ay_synth.h"
#include "sid_synth.h"
#include "midi_synth.h"
#include "opl2_fast.h"

_Static_assert(OPL2F_BLOCK_SAMPLES == MIDI_BLOCK_SAMPLES, "Synth block size mismatch");

/* Only one synth engine is active at a time. */
static union {
    tandy_synth_t tandy;
    cms_synth_t   cms;
    ay_synth_t    ay;
    sid_synth_t   sid;
    midi_synth_t  midi;
    opl2_fast_t   opl2;
} g_synth;

/* 96 kHz output frames for each synth sample. The synths run at 24, 32 or 48 kHz. */
static const uint8_t g_frame_repeat[VOX_DEV_COUNT] = {
    [VOX_DEV_OPL2] = 3u, [VOX_DEV_TANDY] = 2u, [VOX_DEV_CMS] = 2u,
    [VOX_DEV_MIDI] = 4u, [VOX_DEV_SID] = 3u,   [VOX_DEV_AY] = 3u
};

static vox_dev_id_t g_active_dev;
static uint32_t     g_lpt_prev;
static uint8_t      g_opl2_addr;

/* Register writes. The capture ISR fills the FIFO and the main loop drains it. */
#define CMD_FIFO_MASK (SND2LPT_CMD_FIFO_SIZE - 1u)
static volatile uint16_t g_cmd_fifo[SND2LPT_CMD_FIFO_SIZE];
static volatile uint32_t g_cmd_head;
static volatile uint32_t g_cmd_tail;

/* Direct-DAC device state (Stereo-On-1 and DSS). */
static volatile uint8_t g_stereo_l;
static volatile uint8_t g_stereo_r;

#define DSS_FIFO_SIZE 16u
#define DSS_RATE_HZ   7000u
static volatile uint8_t  g_dss_fifo[DSS_FIFO_SIZE];
static volatile uint32_t g_dss_head;
static volatile uint32_t g_dss_tail;
static uint32_t          g_dss_phase;
static uint8_t           g_dss_sample;

/* Mode switch state (button and LPT command). */
static bool     g_btn_candidate;
static bool     g_btn_state;
static bool     g_btn_held;
static uint32_t g_btn_since;
static bool     g_pcvx_armed;

/* ---------------- LPT capture ---------------- */

static void cmd_fifo_push(uint32_t word) {
    uint32_t next = (g_cmd_head + 1u) & CMD_FIFO_MASK;
    if (next != g_cmd_tail) {
        g_cmd_fifo[g_cmd_head] = (uint16_t)word;
        g_cmd_head = next;
    }
}

static void dss_push(uint8_t sample) {
    if (g_dss_head - g_dss_tail < DSS_FIFO_SIZE) {
        g_dss_fifo[g_dss_head % DSS_FIFO_SIZE] = sample;
        g_dss_head++;
    }
    if (g_dss_head - g_dss_tail >= DSS_FIFO_SIZE) {
        gpio_put(PIN_LPT_ACK, true);
    }
}

/* FIFO words hold data in bits 0..7, STROBE (address or data) in bit 8 and the target in bits 9..10. */
static void lpt_control_event(uint32_t now, uint32_t rose, uint32_t fell) {
    uint32_t word = now & (LPT_STROBE | 0xFFu);

    switch (g_active_dev) {
    case VOX_DEV_STEREO:
        if (rose & LPT_STROBE) { g_stereo_r = (uint8_t)now; }
        if (rose & LPT_AUTOFEED) { g_stereo_l = (uint8_t)now; }
        break;

    case VOX_DEV_DSS:
        if (rose & LPT_SELIN) { dss_push((uint8_t)now); }
        break;

    case VOX_DEV_OPL2:
        if (fell & LPT_INIT) { cmd_fifo_push(word); }
        break;

    case VOX_DEV_TANDY:
        /* TNDLPT raises INIT with STROBE=1, then polls ACK LOW and HIGH. */
        if ((rose & LPT_INIT) && (now & LPT_STROBE)) {
            cmd_fifo_push(word);
            pio_sm_put(LPT_PIO, SM_ACK, 0u);
        }
        break;

    case VOX_DEV_CMS:
        /* SELIN is /CS1 and AUTOFEED is /CS2. */
        if (fell & LPT_INIT) {
            if (!(now & LPT_SELIN)) { cmd_fifo_push(word); }
            if (!(now & LPT_AUTOFEED)) { cmd_fifo_push((1u << 9) | word); }
        }
        break;

    case VOX_DEV_MIDI:
        if (rose & LPT_INIT) { cmd_fifo_push(word); }
        break;

    case VOX_DEV_SID:
    case VOX_DEV_AY: {
        /* One of three select lines falls while the other two stay high. */
        uint32_t low = ~now & (LPT_SELIN | LPT_AUTOFEED | LPT_INIT);
        if ((fell & LPT_SELIN) && low == LPT_SELIN) {
            cmd_fifo_push(word);
        } else if ((fell & LPT_AUTOFEED) && low == LPT_AUTOFEED && g_active_dev == VOX_DEV_AY) {
            cmd_fifo_push((1u << 9) | word);
        } else if ((fell & LPT_INIT) && low == LPT_INIT) {
            cmd_fifo_push((2u << 9) | word);
        }
        break;
    }

    default:
        break;
    }
}

static void lpt_capture_isr(void) {
    while (!pio_sm_is_rx_fifo_empty(LPT_PIO, SM_CAPTURE)) {
        uint32_t now = pio_sm_get(LPT_PIO, SM_CAPTURE) & LPT_LEVELS;
        uint32_t prev = g_lpt_prev;
        g_lpt_prev = now;
        lpt_control_event(now, now & ~prev, prev & ~now);
    }
}

/* ---------------- Device lifecycle ---------------- */

/* PIO drives the handshake line of these modes. Software drives the other status lines. */
static void route_status_lines(vox_dev_id_t dev) {
    gpio_put_masked((1u << PIN_LPT_ACK) | (1u << PIN_LPT_BUSY) | (1u << PIN_LPT_PE), 0u);
    gpio_set_function(PIN_LPT_ACK, dev == VOX_DEV_TANDY ? LPT_PIO_FUNC : GPIO_FUNC_SIO);
    gpio_set_function(PIN_LPT_BUSY, dev == VOX_DEV_STEREO ? LPT_PIO_FUNC : GPIO_FUNC_SIO);
    gpio_set_function(PIN_LPT_PE, dev == VOX_DEV_FTL ? LPT_PIO_FUNC : GPIO_FUNC_SIO);
}

/* Gives all status lines to software and stops the sound. vox_device_select starts a device again. */
static void vox_device_stop(void) {
    irq_set_enabled(LPT_PIO_IRQ, false);
    route_status_lines(VOX_DEV_COVOX);
    audio_reset();
}

static void vox_device_select(vox_dev_id_t dev) {
    irq_set_enabled(LPT_PIO_IRQ, false);
    g_active_dev = dev;
    g_cmd_head = 0u;
    g_cmd_tail = 0u;
    g_dss_head = 0u;
    g_dss_tail = 0u;
    g_dss_phase = 0u;
    g_dss_sample = 0x80u;
    g_stereo_l = 0x80u;
    g_stereo_r = 0x80u;
    g_opl2_addr = 0u;
    route_status_lines(dev);

    switch (dev) {
    case VOX_DEV_OPL2:  opl2_fast_reset(&g_synth.opl2);   break;
    case VOX_DEV_TANDY: tandy_synth_reset(&g_synth.tandy); break;
    case VOX_DEV_CMS:   cms_synth_reset(&g_synth.cms);    break;
    case VOX_DEV_MIDI:  midi_synth_reset(&g_synth.midi);  break;
    case VOX_DEV_SID:   sid_synth_reset(&g_synth.sid);    break;
    case VOX_DEV_AY:    ay_synth_reset(&g_synth.ay);      break;
    default: break;
    }

    audio_reset();
    pio_sm_clear_fifos(AUDIO_PIO, SM_SAMPLE);
    pio_sm_clear_fifos(LPT_PIO, SM_CAPTURE);
    g_lpt_prev = lpt_levels();
    irq_set_enabled(LPT_PIO_IRQ, true);
}

void vox_devices_init(void) {
    irq_set_exclusive_handler(LPT_PIO_IRQ, lpt_capture_isr);
    vox_device_select(SND2LPT_DEFAULT_DEV);
}

/* ---------------- Mode switching and link test ---------------- */

enum { ECHO_TIMEOUT_MS = 600u };

/* SND2LPT DIAG: after 8 ms of quiet, any input change clocks out the previous levels.
 * Toggling the whole bus avoids dependence on one correctly wired clock pin. */
static void lpt_echo(uint32_t timeout_ms) {
    vox_device_stop();

    uint32_t previous = lpt_levels(), sample = 0u, bit = 16u;
    uint32_t start = time_us_32(), last_change = start;
    while (time_us_32() - start < timeout_ms * 1000u) {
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
            bool busy = ((sample | 0x3000u) >> bit) & 1u;
            gpio_put(PIN_LPT_ACK, ((sample | 0xA000u) >> bit) & 1u);
            gpio_put(PIN_LPT_BUSY, busy);
            gpio_put(PIN_LPT_PE, busy);
            if (++bit == 16u) {
                start = now;
                timeout_ms = ECHO_TIMEOUT_MS;
            }
        }
    }
    vox_device_select(g_active_dev);
}

static void poll_button(void) {
    uint32_t now = time_us_32();
    bool pressed = !gpio_get(PIN_MODE_BUTTON);
    if (pressed != g_btn_candidate) {
        g_btn_candidate = pressed;
        g_btn_since = now;
    } else if (pressed != g_btn_state) {
        if (now - g_btn_since >= 20000u) {
            g_btn_state = pressed;
            g_btn_held = false;
            if (pressed) {
                vox_device_select((vox_dev_id_t)((g_active_dev + 1u) % VOX_DEV_COUNT));
            }
        }
    } else if (pressed && !g_btn_held && now - g_btn_since >= 1000000u) {
        g_btn_held = true;
        lpt_echo(12000u);
    }
}

/* DOS mode command: STROBE=1, AUTOFEED=0, INIT=1, SELIN=0 for at least 50 us. */
static bool mode_command_active(uint32_t levels) {
    return (levels & LPT_CONTROL) == (LPT_STROBE | LPT_INIT);
}

static void poll_mode_command(void) {
    uint32_t levels = lpt_levels();
    if (!mode_command_active(levels)) {
        if (!(levels & LPT_STROBE)) { g_pcvx_armed = false; }
        return;
    }
    if (g_pcvx_armed) { return; }
    busy_wait_us_32(50u);
    levels = lpt_levels();
    if (!mode_command_active(levels)) { return; }
    g_pcvx_armed = true;

    uint8_t cmd = (uint8_t)levels;
    if (cmd == 0xEBu) {
        lpt_echo(ECHO_TIMEOUT_MS);
    } else if (cmd == 0xEDu) {
        vox_device_stop();
        lpt_flash();
        vox_device_select(g_active_dev);
    } else if (!__builtin_parity(cmd) && (cmd >> 6) == 3u) {
        uint32_t wanted = ((cmd >> 1) & 31u) - 2u;
        if (wanted < VOX_DEV_COUNT) {
            vox_device_select((vox_dev_id_t)wanted);
        }
    }
}

/* ---------------- Audio rendering ---------------- */

static uint32_t median3_u8(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t hi = (a < b) ? b : a;
    uint32_t lo = (a < b) ? a : b;
    if (c >= hi) { return hi; }
    if (c >= lo) { return c; }
    return lo;
}

static uint32_t dss_next(void) {
    g_dss_phase += DSS_RATE_HZ;
    if (g_dss_phase >= SND2LPT_PWM_CARRIER_HZ) {
        g_dss_phase -= SND2LPT_PWM_CARRIER_HZ;
        uint32_t irq = save_and_disable_interrupts();
        if (g_dss_head != g_dss_tail) {
            g_dss_sample = g_dss_fifo[g_dss_tail % DSS_FIFO_SIZE];
            g_dss_tail++;
            gpio_put(PIN_LPT_ACK, false);
        }
        restore_interrupts(irq);
    }
    return g_dss_sample;
}

/* The LPT sampler gives one word for each output frame and sets the pace. */
static void render_direct(vox_dev_id_t dev) {
    while (!pio_sm_is_rx_fifo_empty(AUDIO_PIO, SM_SAMPLE)) {
        uint32_t reads = pio_sm_get(AUDIO_PIO, SM_SAMPLE);
        uint32_t left, right;
        if (dev == VOX_DEV_STEREO) {
            left = g_stereo_l;
            right = g_stereo_r;
        } else if (dev == VOX_DEV_DSS) {
            left = right = dss_next();
        } else {
            left = right = median3_u8((reads >> 8) & 0xFFu, (reads >> 16) & 0xFFu, reads >> 24);
        }
        audio_put((int32_t)(left << 8) - 32768, (int32_t)(right << 8) - 32768, 1u);
    }
}

static void drain_cmd_fifo(vox_dev_id_t dev) {
    /* Leave time for audio even when the host keeps writing. */
    for (unsigned n = 0; n < 16u && g_cmd_tail != g_cmd_head; ++n) {
        uint32_t word = g_cmd_fifo[g_cmd_tail];
        g_cmd_tail = (g_cmd_tail + 1u) & CMD_FIFO_MASK;
        uint8_t target = (uint8_t)(word >> 9);
        uint8_t flag = (uint8_t)((word >> 8) & 1u);
        uint8_t val = (uint8_t)word;

        switch (dev) {
        case VOX_DEV_OPL2:
            if (flag) {
                opl2_fast_write(&g_synth.opl2, g_opl2_addr, val);
            } else {
                g_opl2_addr = val;
            }
            break;
        case VOX_DEV_TANDY:
            tandy_synth_write(&g_synth.tandy, val);
            break;
        case VOX_DEV_CMS:
            cms_synth_write(&g_synth.cms, target, flag, val);
            break;
        case VOX_DEV_MIDI:
            if (flag) {
                midi_synth_write_cmd(&g_synth.midi, val);
            } else {
                midi_synth_write_byte(&g_synth.midi, val);
            }
            break;
        case VOX_DEV_SID:
            if (target == 0u) {
                if (flag) {
                    sid_synth_write(&g_synth.sid, g_synth.sid.reg_addr, val);
                } else {
                    g_synth.sid.reg_addr = val & 0x1Fu;
                }
            } else if (flag) {
                sid_synth_reset(&g_synth.sid);
            }
            break;
        case VOX_DEV_AY:
            if (target < 2u) {
                ay_synth_write(&g_synth.ay, target, flag, val);
            } else if (flag) {
                ay_synth_reset(&g_synth.ay);
            } else {
                ay_synth_write_dac(&g_synth.ay, val);
            }
            break;
        default:
            break;
        }
    }
}

static void render_block(vox_dev_id_t dev, uint32_t repeat) {
    if (audio_space() < OPL2F_BLOCK_SAMPLES * repeat) { return; }

    int16_t left[OPL2F_BLOCK_SAMPLES];
    int16_t right[OPL2F_BLOCK_SAMPLES];
    const int16_t *second = right;
    if (dev == VOX_DEV_OPL2) {
        opl2_fast_render16(&g_synth.opl2, left);
        second = left;
    } else {
        midi_synth_render16(&g_synth.midi, left, right);
    }
    for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
        audio_put(left[i], second[i], repeat);
    }
}

static void render_sample(vox_dev_id_t dev, uint32_t repeat) {
    if (audio_space() < repeat) { return; }

    int16_t left = 0, right = 0;
    switch (dev) {
    case VOX_DEV_TANDY: left = right = tandy_synth_sample(&g_synth.tandy); break;
    case VOX_DEV_SID:   left = right = sid_synth_sample(&g_synth.sid);     break;
    case VOX_DEV_CMS:   cms_synth_sample(&g_synth.cms, &left, &right);     break;
    default:            ay_synth_sample(&g_synth.ay, &left, &right);       break;
    }
    audio_put(left, right, repeat);
}

void vox_device_poll(void) {
    poll_button();
    poll_mode_command();

    vox_dev_id_t dev = g_active_dev;
    if (dev < VOX_DEV_OPL2) {
        render_direct(dev);
        return;
    }

    drain_cmd_fifo(dev);
    if (dev == VOX_DEV_OPL2 || dev == VOX_DEV_MIDI) {
        render_block(dev, g_frame_repeat[dev]);
    } else {
        render_sample(dev, g_frame_repeat[dev]);
    }
}

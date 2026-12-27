/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stdint.h>
#include "ch32_devices.h"
#include "ch32_hal.h"
#include "../common/lpt_reply.h"

#if defined(CH32_EDITION_OPL2)
#include "opl2_fast.h"
#elif defined(CH32_EDITION_MIDI)
#include "midi_synth.h"
#else
#include "square_synth.h"
#include "ay_synth.h"
#endif

/* Single shared SRAM union for active synth engine. */
typedef union {
#if defined(CH32_EDITION_OPL2)
    opl2_fast_t   opl2;
#elif defined(CH32_EDITION_MIDI)
    midi_synth_t  midi;
#else
    tandy_synth_t tandy;
    cms_synth_t   cms;
    ay_synth_t    ay;
#endif
} vox_synth_mem_t;

static vox_synth_mem_t g_synth;
static volatile vox_dev_id_t g_active_dev = VOX_DEV_COVOX;

#define CMD_FIFO_MASK (SND2LPT_CMD_FIFO_SIZE - 1u)
static volatile uint16_t g_cmd_fifo[SND2LPT_CMD_FIFO_SIZE];
static volatile uint8_t  g_cmd_head;
static volatile uint8_t  g_cmd_tail;

#define AUDIO_BUF_MASK (SND2LPT_AUDIO_BUF_SIZE - 1u)
#if defined(CH32_EDITION_OPL2)
/* OPL2 is mono: store 16-bit offset-binary frames to save 64 B of 2 KB SRAM. */
static volatile uint16_t g_audio[SND2LPT_AUDIO_BUF_SIZE];
#else
static volatile uint32_t g_audio[SND2LPT_AUDIO_BUF_SIZE];
#endif
static volatile uint8_t  g_audio_head;
static volatile uint8_t  g_audio_tail;

/* First-order error-diffusion accumulators (always in [0..65535]). */
static uint32_t g_pwm_err_l;
static uint32_t g_pwm_err_r;

/* Direct-DAC device state (Stereo-On-1 and DSS). */
static volatile uint8_t g_stereo_l = 0x80u;
static volatile uint8_t g_stereo_r = 0x80u;

#define DSS_FIFO_SIZE 16u
static volatile uint8_t g_dss_fifo[DSS_FIFO_SIZE];
static volatile uint8_t g_dss_head;
static volatile uint8_t g_dss_tail;
static uint32_t         g_dss_phase;
static uint8_t          g_dss_sample = 0x80u;

#if defined(CH32_EDITION_OPL2)
static uint8_t g_opl2_addr;
#endif

/* Mode switch debounce state (PA2 button + PCVX.COM / SND2LPT.COM LPT sequence). */
static uint8_t  g_btn_state;
static uint8_t  g_btn_candidate;
static uint32_t g_btn_since;
static uint8_t  g_pcvx_armed;

#if defined(CH32_EDITION_OPL2)
static const uint8_t k_mode_order[] = {
    VOX_DEV_COVOX, VOX_DEV_STEREO, VOX_DEV_FTL, VOX_DEV_DSS, VOX_DEV_OPL2
};
#elif defined(CH32_EDITION_MIDI)
static const uint8_t k_mode_order[] = {
    VOX_DEV_COVOX, VOX_DEV_STEREO, VOX_DEV_FTL, VOX_DEV_DSS, VOX_DEV_MIDI
};
#else
static const uint8_t k_mode_order[] = {
    VOX_DEV_COVOX, VOX_DEV_STEREO, VOX_DEV_FTL, VOX_DEV_DSS,
    VOX_DEV_TANDY, VOX_DEV_CMS, VOX_DEV_AY
};
#endif

#if !defined(CH32_EDITION_OPL2)
static inline uint32_t stereo_frame(int16_t left, int16_t right) {
    return ((uint16_t)left | ((uint32_t)(uint16_t)right << 16)) ^ 0x80008000u;
}
#endif

static inline uint32_t median3_u8(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t hi = (a < b) ? b : a;
    uint32_t lo = (a < b) ? a : b;
    if (c >= hi) { return hi; }
    if (c >= lo) { return c; }
    return lo;
}

static inline void cmd_fifo_push_isr(uint16_t word) {
    uint8_t next = (uint8_t)((g_cmd_head + 1u) & CMD_FIFO_MASK);
    if (next != g_cmd_tail) {
        g_cmd_fifo[g_cmd_head] = word;
        g_cmd_head = next;
    }
}

/* Shift-only multiply by 499 (ARR at 48 MHz / 96 kHz): avoids __mulsi3 on RV32EC. */
static inline uint32_t mul499(uint32_t x) {
    return (x << 9) - (x << 3) - (x << 2) - x;
}

static inline void pwm_write_mono_inline(uint16_t sample_u16) {
    uint32_t acc = mul499(sample_u16) + g_pwm_err_l;
    g_pwm_err_l = acc & 0xFFFFu;
    uint32_t duty = acc >> 16;
    CH32_TIM2->CH3CVR = duty;
    CH32_TIM2->CH4CVR = duty;
}

static inline void pwm_write_stereo_inline(uint16_t left_u16, uint16_t right_u16) {
    uint32_t acc_l = mul499(left_u16) + g_pwm_err_l;
    g_pwm_err_l = acc_l & 0xFFFFu;
    CH32_TIM2->CH3CVR = acc_l >> 16;

    uint32_t acc_r = mul499(right_u16) + g_pwm_err_r;
    g_pwm_err_r = acc_r & 0xFFFFu;
    CH32_TIM2->CH4CVR = acc_r >> 16;
}

/* ---------------- Real-time Interrupt Handlers ---------------- */

__attribute__((interrupt))
void EXTI7_0_IRQHandler(void) {
    /* Snapshot data (GPIOC) and control (GPIOD) before clearing pending bits. */
    uint32_t pc = CH32_GPIOC->INDR;
    uint32_t pd = CH32_GPIOD->INDR;
    uint32_t pr = CH32_EXTI->INTFR & 0xFFu;
    CH32_EXTI->INTFR = pr;
    uint8_t d = (uint8_t)(pc & 0xFFu);
    vox_dev_id_t dev = g_active_dev;

    /* PD0 = STROBE (EXTI0), PD2 = AUTOFEED (EXTI2), PD3 = INIT (EXTI3), PD4 = SELIN (EXTI4). */
    if (dev == VOX_DEV_STEREO) {
        if (pr & (1u << 0)) {
            g_stereo_r = d;
        }
        if (pr & (1u << 2)) {
            g_stereo_l = d;
        }
        return;
    }

    if (pr & (1u << 3)) {
        /* PD3 = INIT edge. */
#if defined(CH32_EDITION_OPL2)
        if (dev == VOX_DEV_OPL2) {
            cmd_fifo_push_isr((uint16_t)(((pd & 1u) << 8) | d));
        }
#elif defined(CH32_EDITION_MIDI)
        if (dev == VOX_DEV_MIDI) {
            /* DreamBlaster S2P: INIT rises, PD0=0 MIDI data byte, PD0=1 MPU-401 command. */
            cmd_fifo_push_isr((uint16_t)(((pd & 1u) << 8) | d));
        }
#else
        if (dev == VOX_DEV_TANDY) {
            /* TNDLPT writes 0x0C (INIT rises, STROBE=1) and polls ACK LOW then HIGH (~8 us). */
            if ((pd & 1u) != 0u) {
                cmd_fifo_push_isr((uint16_t)d);
                lpt_set_ack(0u);
                /* Schedule TIM2 CH1 compare 384 ticks (8.0 us) ahead in [0..499]. */
                uint32_t target = CH32_TIM2->CNT + 384u;
                if (target >= 500u) {
                    target -= 500u;
                }
                CH32_TIM2->CH1CVR = target;
                CH32_TIM2->INTFR = 0u;
                CH32_TIM2->DMAINTENR = 2u; /* CC1IE */
            }
        } else if (dev == VOX_DEV_CMS) {
            /* CMSLPT: PD0=A0 (1=addr, 0=data), PD4=/CS1 (LOW), PD2=/CS2 (LOW). */
            uint16_t is_addr = (uint16_t)(pd & 1u);
            if ((pd & (1u << 4)) == 0u) {
                cmd_fifo_push_isr((uint16_t)((0u << 9) | (is_addr << 8) | d));
            }
            if ((pd & (1u << 2)) == 0u) {
                cmd_fifo_push_isr((uint16_t)((1u << 9) | (is_addr << 8) | d));
            }
        } else if (dev == VOX_DEV_AY) {
            /* AYLPT INIT falls (SELIN=1, AUTOFEED=1): STROBE=0 DAC, STROBE=1 reset. */
            if ((pd & ((1u << 4) | (1u << 2))) == ((1u << 4) | (1u << 2))) {
                cmd_fifo_push_isr((uint16_t)((2u << 9) | ((pd & 1u) << 8) | d));
            }
        }
#endif
    }

    if (pr & (1u << 4)) {
        /* PD4 = SELIN edge. */
        if (dev == VOX_DEV_DSS) {
            uint8_t used = (uint8_t)(g_dss_head - g_dss_tail);
            if (used < DSS_FIFO_SIZE) {
                g_dss_fifo[g_dss_head & (DSS_FIFO_SIZE - 1u)] = d;
                g_dss_head++;
                used++;
            }
            if (used >= DSS_FIFO_SIZE) {
                lpt_set_ack(1u);
            }
        }
#if defined(CH32_EDITION_PSG)
        else if (dev == VOX_DEV_AY) {
            /* AYLPT Chip 0: SELIN falls with AUTOFEED=1 and INIT=1, STROBE=0 addr or 1 data. */
            if ((pd & ((1u << 2) | (1u << 3))) == ((1u << 2) | (1u << 3))) {
                cmd_fifo_push_isr((uint16_t)(((pd & 1u) << 8) | d));
            }
        }
#endif
    }

#if defined(CH32_EDITION_PSG)
    if ((pr & (1u << 2)) != 0u && dev == VOX_DEV_AY) {
        /* AYLPT Chip 1: AUTOFEED falls with SELIN=1 and INIT=1, STROBE=0 addr or 1 data. */
        if ((pd & ((1u << 4) | (1u << 3))) == ((1u << 4) | (1u << 3))) {
            cmd_fifo_push_isr((uint16_t)((1u << 9) | ((pd & 1u) << 8) | d));
        }
    }
#endif
}

__attribute__((interrupt))
void TIM2_IRQHandler(void) {
    if (CH32_TIM2->INTFR & CH32_TIM2->DMAINTENR & 2u) {
        CH32_TIM2->DMAINTENR = 0u;
        CH32_TIM2->INTFR = 0u;
        lpt_set_ack(1u);
    }
}

__attribute__((interrupt))
void TIM1_UP_IRQHandler(void) {
    CH32_TIM1->INTFR = 0u;
    vox_dev_id_t dev = g_active_dev;

    if (dev >= VOX_DEV_OPL2) {
        uint8_t tail = g_audio_tail;
        if (tail == g_audio_head) {
            CH32_TIM2->CH3CVR = 250u;
            CH32_TIM2->CH4CVR = 250u;
            return;
        }
#if defined(CH32_EDITION_OPL2)
        uint16_t s = g_audio[tail];
        g_audio_tail = (uint8_t)((tail + 1u) & AUDIO_BUF_MASK);
        pwm_write_mono_inline(s);
#else
        uint32_t frame = g_audio[tail];
        g_audio_tail = (uint8_t)((tail + 1u) & AUDIO_BUF_MASK);
        pwm_write_stereo_inline((uint16_t)frame, (uint16_t)(frame >> 16));
#endif
        return;
    }

    if (dev == VOX_DEV_STEREO) {
        pwm_write_stereo_inline((uint16_t)((uint32_t)g_stereo_l << 8),
                                (uint16_t)((uint32_t)g_stereo_r << 8));
        return;
    }

    uint16_t sample;
    if (dev == VOX_DEV_COVOX || dev == VOX_DEV_FTL) {
        uint32_t s1 = lpt_read_data();
        uint32_t s2 = lpt_read_data();
        uint32_t s3 = lpt_read_data();
        sample = (uint16_t)(median3_u8(s1, s2, s3) << 8);
    } else {
        /* VOX_DEV_DSS: 48 kHz ISR stepping an exact 7.000 kHz DSS FIFO pop accumulator. */
        g_dss_phase += 7000u;
        if (g_dss_phase >= SND2LPT_SYNTH_RATE_HZ) {
            g_dss_phase -= SND2LPT_SYNTH_RATE_HZ;
            if (g_dss_head != g_dss_tail) {
                g_dss_sample = g_dss_fifo[g_dss_tail & (DSS_FIFO_SIZE - 1u)];
                g_dss_tail++;
                lpt_set_ack(0u);
            }
        }
        sample = (uint16_t)((uint32_t)g_dss_sample << 8);
    }
    pwm_write_mono_inline(sample);
}

/* ---------------- Device Lifecycle & Main-Loop Synthesis ---------------- */

static int32_t find_mode_index(vox_dev_id_t dev) {
    for (uint32_t i = 0u; i < sizeof(k_mode_order); ++i) {
        if (k_mode_order[i] == (uint8_t)dev) {
            return (int32_t)i;
        }
    }
    return -1;
}

static void stop_device_irqs(void) {
    vox_exti_disable_all();
    CH32_TIM1->DMAINTENR &= ~1u;
    CH32_TIM2->DMAINTENR = 0u;
    CH32_TIM2->INTFR = 0u;
    pfic_clear_pending(CH32_IRQ_TIM2);
}

static void vox_device_select(vox_dev_id_t dev) {
    if (find_mode_index(dev) < 0) {
        return;
    }

    stop_device_irqs();
    g_active_dev = dev;
    g_cmd_head = 0u;
    g_cmd_tail = 0u;
    g_audio_head = 0u;
    g_audio_tail = 0u;
    g_dss_head = 0u;
    g_dss_tail = 0u;
    g_dss_phase = 0u;
    g_dss_sample = 0x80u;
    g_stereo_l = 0x80u;
    g_stereo_r = 0x80u;
#if defined(CH32_EDITION_OPL2)
    g_opl2_addr = 0u;
#endif
    lpt_set_ack(0u);

    switch (dev) {
    case VOX_DEV_COVOX:
    case VOX_DEV_FTL:
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_STEREO:
        vox_exti_enable_line(0u, CH32_PORT_D, 1u, 0u); /* PD0 STROBE rising   */
        vox_exti_enable_line(2u, CH32_PORT_D, 1u, 0u); /* PD2 AUTOFEED rising */
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_DSS:
        vox_exti_enable_line(4u, CH32_PORT_D, 1u, 0u); /* PD4 SELIN rising */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

#if defined(CH32_EDITION_OPL2)
    case VOX_DEV_OPL2:
        opl2_fast_reset(&g_synth.opl2);
        vox_exti_enable_line(3u, CH32_PORT_D, 0u, 1u); /* PD3 INIT falling */
        vox_pwm_set_irq_div(3u); /* 24 kHz ISR (96 kHz PWM / 4) */
        break;
#elif defined(CH32_EDITION_MIDI)
    case VOX_DEV_MIDI:
        midi_synth_reset(&g_synth.midi);
        vox_exti_enable_line(3u, CH32_PORT_D, 1u, 0u); /* PD3 INIT rising */
        vox_pwm_set_irq_div(3u); /* 24 kHz ISR (96 kHz PWM / 4) */
        break;
#else
    case VOX_DEV_TANDY:
        tandy_synth_reset(&g_synth.tandy);
        lpt_set_ack(1u); /* TNDLPT idles with ACK HIGH. */
        vox_exti_enable_line(3u, CH32_PORT_D, 1u, 0u); /* PD3 INIT rising */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    case VOX_DEV_CMS:
        cms_synth_reset(&g_synth.cms);
        vox_exti_enable_line(3u, CH32_PORT_D, 0u, 1u); /* PD3 INIT falling */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    case VOX_DEV_AY:
        ay_synth_reset(&g_synth.ay);
        vox_exti_enable_line(4u, CH32_PORT_D, 0u, 1u); /* PD4 SELIN falling (Chip 0) */
        vox_exti_enable_line(2u, CH32_PORT_D, 0u, 1u); /* PD2 AUTOFEED falling (Chip 1) */
        vox_exti_enable_line(3u, CH32_PORT_D, 0u, 1u); /* PD3 INIT falling (DAC or reset) */
        vox_pwm_set_irq_div(2u); /* 32 kHz ISR */
        break;
#endif

    default:
        vox_pwm_set_irq_div(1u);
        break;
    }
}

void vox_devices_init(vox_dev_id_t initial_dev) {
    g_btn_state = (uint8_t)vox_button_pressed();
    g_btn_candidate = g_btn_state;
    g_btn_since = CH32_STK->CNT;
    vox_device_select(initial_dev);
}

static void drain_cmd_fifo(vox_dev_id_t dev) {
    for (unsigned n = 0u; n < 16u && g_cmd_tail != g_cmd_head; ++n) {
        uint16_t word = g_cmd_fifo[g_cmd_tail];
        g_cmd_tail = (uint8_t)((g_cmd_tail + 1u) & CMD_FIFO_MASK);

#if defined(CH32_EDITION_OPL2)
        if (dev == VOX_DEV_OPL2) {
            if ((word & 0x0100u) == 0u) {
                g_opl2_addr = (uint8_t)(word & 0xFFu);
            } else {
                opl2_fast_write(&g_synth.opl2, g_opl2_addr, (uint8_t)(word & 0xFFu));
            }
        }
#elif defined(CH32_EDITION_MIDI)
        if (dev == VOX_DEV_MIDI) {
            if ((word & 0x0100u) == 0u) {
                midi_synth_write_byte(&g_synth.midi, (uint8_t)(word & 0xFFu));
            } else {
                midi_synth_write_cmd(&g_synth.midi, (uint8_t)(word & 0xFFu));
            }
        }
#else
        if (dev == VOX_DEV_TANDY) {
            tandy_synth_write(&g_synth.tandy, (uint8_t)(word & 0xFFu));
        } else if (dev == VOX_DEV_CMS) {
            uint8_t chip = (uint8_t)((word >> 9) & 1u);
            uint8_t is_addr = (uint8_t)((word >> 8) & 1u);
            cms_synth_write(&g_synth.cms, chip, is_addr, (uint8_t)(word & 0xFFu));
        } else if (dev == VOX_DEV_AY) {
            uint8_t tag = (uint8_t)((word >> 9) & 3u);
            uint8_t flag = (uint8_t)((word >> 8) & 1u);
            uint8_t val = (uint8_t)(word & 0xFFu);
            if (tag < 2u) {
                ay_synth_write(&g_synth.ay, tag, flag, val);
            } else if (flag == 0u) {
                ay_synth_write_dac(&g_synth.ay, val);
            } else {
                ay_synth_reset(&g_synth.ay);
            }
        }
#endif
    }
}

static uint32_t pcvx_check_parity(uint8_t cmd) {
    uint32_t x = cmd;
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return (x & 1u) ^ 1u;
}

static uint32_t pcvx_seq_active(void) {
    /* STROBE=1 (PD0), AUTOFEED=0 (PD2), INIT=1 (PD3), SELIN=0 (PD4). */
    return (CH32_GPIOD->INDR & ((1u << 0) | (1u << 2) | (1u << 3) | (1u << 4))) ==
           ((1u << 0) | (1u << 3));
}

static uint32_t lpt_levels(void) {
    uint32_t pd = CH32_GPIOD->INDR;
    return lpt_read_data() | ((pd & 1u) << 8) | ((pd & 0x1Cu) << 7);
}

/* Only ACK is wired on CH32. Tag C identifies this single return path. */
static void lpt_echo(void) {
    uint32_t previous = lpt_levels(), sample = 0u, bit = 16u;
    uint32_t start = CH32_STK->CNT, last = start;
    stop_device_irqs();
    while (CH32_STK->CNT - start < 600000u * 48u) {
        if (lpt_levels() == previous) continue;
        vox_delay_us(2u);
        uint32_t levels = lpt_levels();
        if (levels == previous) continue;
        uint32_t now = CH32_STK->CNT;
        if (now - last >= 8000u * 48u) {
            sample = previous | 0xC000u;
            bit = 0u;
        }
        last = now;
        previous = levels;
        if (bit < 16u) {
            lpt_set_ack((sample >> bit) & 1u);
            if (++bit == 16u) start = now;
        }
    }
    vox_device_select(g_active_dev);
}

static void poll_mode_inputs(void) {
    /* 20 ms button debounce at 48 MHz (960,000 SysTick counts). */
    uint8_t pressed = (uint8_t)vox_button_pressed();
    if (pressed != g_btn_candidate) {
        g_btn_candidate = pressed;
        g_btn_since = CH32_STK->CNT;
    } else if (pressed != g_btn_state) {
        if ((uint32_t)(CH32_STK->CNT - g_btn_since) >= 960000u) {
            g_btn_state = pressed;
            if (pressed) {
                uint32_t nxt = (uint32_t)find_mode_index(g_active_dev) + 1u;
                vox_device_select((vox_dev_id_t)k_mode_order[nxt < sizeof(k_mode_order) ? nxt : 0u]);
            }
        }
    }

    /* PCVX.COM / SND2LPT.COM LPT mode-switch sequence. */
    if (pcvx_seq_active()) {
        if (!g_pcvx_armed) {
            vox_delay_us(50u);
            if (pcvx_seq_active()) {
                g_pcvx_armed = 1u;
                uint8_t cmd = lpt_read_data();
                if (lpt_feature_request(cmd)) {
                    uint32_t modes = 0;
                    for (unsigned i = 0; i < sizeof(k_mode_order); ++i) modes |= 1u << k_mode_order[i];
                    /* Across all editions CH32 supports modes 0..9 except SID. */
                    lpt_reply(S2L_FEATURES(0x02FFu, modes));
                    lpt_set_ack(g_active_dev == VOX_DEV_TANDY);
                    g_pcvx_armed = lpt_read_strobe();
                } else if (lpt_echo_request(cmd)) {
                    lpt_echo();
                } else if (cmd == 0xEDu) {
                    stop_device_irqs();
                    *(volatile uint32_t *)CH32_BOOT_MAGIC_ADDR = CH32_BOOT_MAGIC_VAL;
                    ch32_reboot_to(CH32_FLASH_STATR_BOOT);
                } else if (pcvx_check_parity(cmd) && (cmd >> 6) == 3u) {
                    int32_t wanted = (int32_t)((cmd >> 1) & 31u) - 2;
                    if (wanted >= 0 && wanted < VOX_DEV_COUNT) {
                        vox_device_select((vox_dev_id_t)wanted);
                    }
                }
            }
        }
    } else if (lpt_read_strobe() == 0u) {
        g_pcvx_armed = 0u;
    }
}

void vox_device_poll(void) {
    poll_mode_inputs();

    vox_dev_id_t dev = g_active_dev;
    if (dev < VOX_DEV_OPL2) {
        return;
    }

    if (g_cmd_tail != g_cmd_head) {
        drain_cmd_fifo(dev);
    }

#if defined(CH32_EDITION_OPL2)
    uint8_t used = (uint8_t)((g_audio_head - g_audio_tail) & AUDIO_BUF_MASK);
    if ((SND2LPT_AUDIO_BUF_SIZE - 1u - used) >= OPL2F_BLOCK_SAMPLES) {
        int16_t blk[OPL2F_BLOCK_SAMPLES];
        opl2_fast_render16(&g_synth.opl2, blk);
        uint8_t h = g_audio_head;
        for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
            g_audio[h] = (uint16_t)((uint16_t)blk[i] ^ 0x8000u);
            h = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
        }
        g_audio_head = h;
    }
#elif defined(CH32_EDITION_MIDI)
    uint8_t used = (uint8_t)((g_audio_head - g_audio_tail) & AUDIO_BUF_MASK);
    if ((SND2LPT_AUDIO_BUF_SIZE - 1u - used) >= MIDI_BLOCK_SAMPLES) {
        int16_t blk_l[MIDI_BLOCK_SAMPLES];
        int16_t blk_r[MIDI_BLOCK_SAMPLES];
        midi_synth_render16(&g_synth.midi, blk_l, blk_r);
        uint8_t h = g_audio_head;
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            g_audio[h] = stereo_frame(blk_l[i], blk_r[i]);
            h = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
        }
        g_audio_head = h;
    }
#else
    uint8_t h = g_audio_head;
    uint8_t next = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
    uint32_t max_burst = 8u;
    while (next != g_audio_tail && max_burst-- > 0u) {
        if (dev == VOX_DEV_TANDY) {
            int16_t s = tandy_synth_sample(&g_synth.tandy);
            g_audio[h] = stereo_frame(s, s);
        } else {
            int16_t l = 0, r = 0;
            if (dev == VOX_DEV_CMS) {
                cms_synth_sample(&g_synth.cms, &l, &r);
            } else if (dev == VOX_DEV_AY) {
                ay_synth_sample(&g_synth.ay, &l, &r);
            }
            g_audio[h] = stereo_frame(l, r);
        }
        h = next;
        g_audio_head = h;
        next = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
        if (g_cmd_tail != g_cmd_head) {
            drain_cmd_fifo(dev);
        }
    }
#endif
}

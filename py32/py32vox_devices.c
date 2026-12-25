/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stdint.h>
#include "py32vox_devices.h"
#include "py32vox_hal.h"
#include "square_synth.h"
#include "ay_synth.h"
#include "sid_synth.h"
#include "midi_synth.h"
#include "opl2_fast.h"

_Static_assert(OPL2F_BLOCK_SAMPLES == MIDI_BLOCK_SAMPLES, "Synth block size mismatch");

/* Single shared SRAM union: only one synth engine is active at a time (~1.0 KB total). */
typedef union {
    tandy_synth_t tandy;
    cms_synth_t   cms;
    ay_synth_t    ay;
    sid_synth_t   sid;
    midi_synth_t  midi;
    opl2_fast_t   opl2;
} vox_synth_mem_t;

static vox_synth_mem_t g_synth;
static volatile vox_dev_id_t g_active_dev = VOX_DEV_COVOX;

/* LPT register-write FIFO filled in EXTI ISR (prio 0) and drained in main loop. */
#define CMD_FIFO_MASK (PY32VOX_CMD_FIFO_SIZE - 1u)
static volatile uint16_t g_cmd_fifo[PY32VOX_CMD_FIFO_SIZE];
static volatile uint16_t g_cmd_head;
static volatile uint16_t g_cmd_tail;

/* Stereo audio ring buffer filled in main loop and consumed in TIM1 ISR (prio 1). */
#define AUDIO_BUF_MASK (PY32VOX_AUDIO_BUF_SIZE - 1u)
static volatile uint32_t g_audio[PY32VOX_AUDIO_BUF_SIZE];
static volatile uint8_t  g_audio_head;
static volatile uint8_t  g_audio_tail;

/* First-order error-diffusion accumulators (always in [0..65535]). */
static uint32_t          g_pwm_err_l;
static uint32_t          g_pwm_err_r;

/* Direct-DAC device state (Stereo-On-1 and DSS). */
static volatile uint8_t  g_stereo_l = 0x80u;
static volatile uint8_t  g_stereo_r = 0x80u;

#define DSS_FIFO_SIZE 16u
static volatile uint8_t  g_dss_fifo[DSS_FIFO_SIZE];
static volatile uint8_t  g_dss_head;
static volatile uint8_t  g_dss_tail;
static uint32_t          g_dss_phase;
static uint8_t           g_dss_sample = 0x80u;

/* Synth helper state. */
static uint8_t           g_opl2_addr;

/* Mode switch debounce state (PF4 button + PCVX.COM LPT sequence). */
static uint8_t           g_btn_state;
static uint8_t           g_btn_candidate;
static uint32_t          g_btn_since;
static uint8_t           g_hold_ticks; /* Remaining 20 ms intervals before manual echo. */
static uint8_t           g_pcvx_armed;

static inline uint32_t stereo_frame(int16_t left, int16_t right) {
    /* Convert both signed lanes to offset binary in one operation. */
    return ((uint16_t)left | ((uint32_t)(uint16_t)right << 16)) ^ 0x80008000u;
}

static inline uint32_t median3_u8(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t hi = (a < b) ? b : a;
    uint32_t lo = (a < b) ? a : b;
    if (c >= hi) { return hi; }
    if (c >= lo) { return c; }
    return lo;
}

static inline void cmd_fifo_push_isr(uint16_t word) {
    uint16_t next = (uint16_t)((g_cmd_head + 1u) & CMD_FIFO_MASK);
    if (next != g_cmd_tail) {
        g_cmd_fifo[g_cmd_head] = word;
        g_cmd_head = next;
    }
}

/* ---------------- Real-time Interrupt Handlers (.ramfunc) ---------------- */

static inline void pwm_write_inline(uint16_t left_u16, uint16_t right_u16) {
    /*
     * 1st-order noise-shaped scaling from [0..65535] into [0..g_vox_pwm_arr].
     * Because err <= 65535, acc < (scale + 1) << 16. The result needs no clamping.
     */
    uint32_t scale = (uint32_t)g_vox_pwm_arr;
    uint32_t acc_l = (uint32_t)left_u16 * scale + g_pwm_err_l;
    g_pwm_err_l = acc_l & 0xFFFFu;
    PY32_TIM1->CCR3 = acc_l >> 16;

    uint32_t acc_r = (uint32_t)right_u16 * scale + g_pwm_err_r;
    g_pwm_err_r = acc_r & 0xFFFFu;
    PY32_TIM3->CCR2 = acc_r >> 16;
}

__attribute__((section(".ramfunc")))
void EXTI0_1_IRQHandler(void) {
    /* Snapshot all LPT input ports before clearing PR. */
    uint32_t pa = PY32_GPIOA->IDR;
    uint32_t pf = PY32_GPIOF->IDR;
    uint32_t pb = PY32_GPIOB->IDR;
    uint32_t pr = PY32_EXTI->PR & 0x3u;
    PY32_EXTI->PR = pr;
    uint8_t d = (uint8_t)(pa & 0xFFu);
    vox_dev_id_t dev = g_active_dev;

    if (dev == VOX_DEV_STEREO) {
        if (pr & (1u << 0)) {
            g_stereo_r = d;
        }
        if (pr & (1u << 1)) {
            g_stereo_l = d;
        }
    } else if (dev == VOX_DEV_AY && (pr & (1u << 1)) != 0u) {
        /* AYLPT Chip 1: AUTOFEED falls while SELIN=1 and INIT=1, PF0=0 addr or PF0=1 data. */
        if ((pb & (1u << 7)) != 0u && (pa & (1u << 12)) != 0u) {
            cmd_fifo_push_isr((uint16_t)((1u << 9) | ((pf & 1u) << 8) | d));
        }
    }
}

__attribute__((section(".ramfunc")))
void EXTI4_15_IRQHandler(void) {
    /* Snapshot all LPT input ports before clearing PR. */
    uint32_t pa = PY32_GPIOA->IDR;
    uint32_t pf = PY32_GPIOF->IDR;
    uint32_t pb = PY32_GPIOB->IDR;
    uint32_t pr = PY32_EXTI->PR & 0xFFF0u;
    PY32_EXTI->PR = pr;
    uint8_t d = (uint8_t)(pa & 0xFFu);
    vox_dev_id_t dev = g_active_dev;

    if (pr & (1u << 12)) {
        /* PA12 = INIT edge (falling: OPL2LPT/CMSLPT, rising: TNDLPT). */
        if (dev == VOX_DEV_OPL2) {
            cmd_fifo_push_isr((uint16_t)(((pf & 1u) << 8) | d));
        } else if (dev == VOX_DEV_TANDY) {
            /* TNDLPT writes 0x0C (INIT rises, STROBE=1) and polls ACK LOW then HIGH (~8 us). */
            if ((pf & 1u) != 0u) {
                cmd_fifo_push_isr((uint16_t)d);
                lpt_set_ack(0u);
                /* End the ACK pulse by compare so audio can run during the wait. */
                PY32_TIM14->CCR1 = (uint16_t)(PY32_TIM14->CNT + (g_vox_pwm_arr + 1u) * 3u / 4u);
                PY32_TIM14->SR = 0u;
                PY32_TIM14->DIER = 2u;
            }
        } else if (dev == VOX_DEV_CMS) {
            /* CMSLPT: PF0=A0 (1=addr, 0=data), PB7=/CS1 (active LOW), PF1=/CS2 (active LOW). */
            uint16_t is_addr = (uint16_t)(pf & 1u);
            if ((pb & (1u << 7)) == 0u) {
                cmd_fifo_push_isr((uint16_t)((0u << 9) | (is_addr << 8) | d));
            }
            if ((pf & (1u << 1)) == 0u) {
                cmd_fifo_push_isr((uint16_t)((1u << 9) | (is_addr << 8) | d));
            }
        } else if (dev == VOX_DEV_MIDI) {
            /* DreamBlaster S2P: INIT rises, PF0=0 MIDI data byte, PF0=1 MPU-401 command. */
            cmd_fifo_push_isr((uint16_t)(((pf & 1u) << 8) | d));
        } else if (dev == VOX_DEV_AY || dev == VOX_DEV_SID) {
            /* INIT falls (SELIN=1, AUTOFEED=1): PF0=0 DAC (AY only), PF0=1 reset. */
            if ((pb & (1u << 7)) != 0u && (pf & (1u << 1)) != 0u) {
                cmd_fifo_push_isr((uint16_t)((2u << 9) | ((pf & 1u) << 8) | d));
            }
        }
    }

    if (pr & (1u << 7)) {
        if (dev == VOX_DEV_STEREO) {
            /* Stereo-On-1 detection mirrors D7 (PA7) onto BUSY (PA14). */
            lpt_set_busy((pa >> 7) & 1u);
        } else if (dev == VOX_DEV_FTL) {
            /* FTL detection mirrors SELIN (PB7) onto PA14 (PAPEREND). */
            lpt_set_busy((pb >> 7) & 1u);
        } else if (dev == VOX_DEV_DSS) {
            /* DSS latches D0..D7 on SELIN rising edge and sets ACK when 16-byte FIFO fills. */
            uint8_t used = (uint8_t)(g_dss_head - g_dss_tail);
            if (used < DSS_FIFO_SIZE) {
                g_dss_fifo[g_dss_head & (DSS_FIFO_SIZE - 1u)] = d;
                g_dss_head++;
                used++;
            }
            if (used >= DSS_FIFO_SIZE) {
                lpt_set_ack(1u);
            }
        } else if (dev == VOX_DEV_AY || dev == VOX_DEV_SID) {
            /* Chip 0 / SID: SELIN falls with AUTOFEED=1 and INIT=1, PF0=0 addr or 1 data. */
            if ((pf & (1u << 1)) != 0u && (pa & (1u << 12)) != 0u) {
                cmd_fifo_push_isr((uint16_t)(((pf & 1u) << 8) | d));
            }
        }
    }
}

__attribute__((section(".ramfunc")))
void TIM14_IRQHandler(void) {
    if (PY32_TIM14->SR & PY32_TIM14->DIER & 2u) {
        PY32_TIM14->DIER = 0u;
        PY32_TIM14->SR = 0u;
        lpt_set_ack(1u);
    }
}

__attribute__((section(".ramfunc")))
void TIM1_BRK_UP_TRG_COM_IRQHandler(void) {
    /* TIM1 enables only UIE. Clear SR directly in this leaf ISR. */
    PY32_TIM1->SR = 0u;
    vox_dev_id_t dev = g_active_dev;
    uint16_t out_l;
    uint16_t out_r;

    if (dev >= VOX_DEV_OPL2) {
        uint8_t tail = g_audio_tail;
        if (tail == g_audio_head) {
            PY32_TIM1->CCR3 = (g_vox_pwm_arr + 1u) >> 1;
            PY32_TIM3->CCR2 = (g_vox_pwm_arr + 1u) >> 1;
            return;
        }
        uint32_t frame = g_audio[tail];
        out_l = (uint16_t)frame;
        out_r = (uint16_t)(frame >> 16);
        g_audio_tail = (uint8_t)((tail + 1u) & AUDIO_BUF_MASK);
    } else if (dev == VOX_DEV_COVOX || dev == VOX_DEV_FTL) {
        /* 96 kHz direct DAC with 3-sample median glitch filter. */
        uint32_t s1 = lpt_read_data();
        uint32_t s2 = lpt_read_data();
        uint32_t s3 = lpt_read_data();
        out_l = (uint16_t)(median3_u8(s1, s2, s3) << 8);
        out_r = out_l;
    } else if (dev == VOX_DEV_STEREO) {
        /* 96 kHz stereo latched DAC. */
        out_l = (uint16_t)((uint32_t)g_stereo_l << 8);
        out_r = (uint16_t)((uint32_t)g_stereo_r << 8);
    } else {
        /* VOX_DEV_DSS: 48 kHz ISR stepping an exact 7.000 kHz DSS FIFO pop accumulator. */
        g_dss_phase += 7000u;
        if (g_dss_phase >= PY32VOX_SYNTH_RATE_HZ) {
            g_dss_phase -= PY32VOX_SYNTH_RATE_HZ;
            __asm__ volatile ("cpsid i" ::: "memory");
            if (g_dss_head != g_dss_tail) {
                g_dss_sample = g_dss_fifo[g_dss_tail & (DSS_FIFO_SIZE - 1u)];
                g_dss_tail++;
                lpt_set_ack(0u);
            }
            __asm__ volatile ("cpsie i" ::: "memory");
        }
        out_l = (uint16_t)((uint32_t)g_dss_sample << 8);
        out_r = out_l;
    }

    pwm_write_inline(out_l, out_r);
}

/* ---------------- Device Lifecycle & Main-Loop Synthesis ---------------- */

static void stop_device_irqs(void) {
    vox_exti_disable_all();
    PY32_TIM1->DIER &= ~1u;

    PY32_TIM14->DIER = 0u;
    PY32_TIM14->SR = 0u;
    PY32_NVIC_ICPR = 1u << PY32_IRQ_TIM14;
}

static void vox_device_select(vox_dev_id_t dev) {
    if (dev >= VOX_DEV_COUNT) {
        dev = VOX_DEV_COVOX;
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
    g_opl2_addr = 0u;

    lpt_set_ack(0u);
    lpt_set_busy(0u);

    switch (dev) {
    case VOX_DEV_COVOX:
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_STEREO:
        lpt_set_busy((PY32_GPIOA->IDR >> 7) & 1u);
        vox_exti_enable_line(0u, 2u, 1u, 0u); /* PF0 STROBE rising    */
        vox_exti_enable_line(1u, 2u, 1u, 0u); /* PF1 AUTOFEED rising  */
        vox_exti_enable_line(7u, 0u, 1u, 1u); /* PA7 D7 both edges    */
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_FTL:
        lpt_set_busy(lpt_read_selin());
        vox_exti_enable_line(7u, 1u, 1u, 1u); /* PB7 SELIN both edges */
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_DSS:
        vox_exti_enable_line(7u, 1u, 1u, 0u); /* PB7 SELIN rising */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    case VOX_DEV_OPL2:
        opl2_fast_reset(&g_synth.opl2);
        vox_exti_enable_line(12u, 0u, 0u, 1u); /* PA12 INIT falling */
        vox_pwm_set_irq_div(2u); /* 32 kHz exact ISR (96 kHz PWM / 3) */
        break;

    case VOX_DEV_TANDY:
        tandy_synth_reset(&g_synth.tandy);
        lpt_set_ack(1u); /* TNDLPT idles with ACK HIGH. */
        vox_exti_enable_line(12u, 0u, 1u, 0u); /* PA12 INIT rising */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    case VOX_DEV_CMS:
        cms_synth_reset(&g_synth.cms);
        vox_exti_enable_line(12u, 0u, 0u, 1u); /* PA12 INIT falling */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    case VOX_DEV_MIDI:
        midi_synth_reset(&g_synth.midi);
        vox_exti_enable_line(12u, 0u, 1u, 0u); /* PA12 INIT rising */
        vox_pwm_set_irq_div(3u); /* 24 kHz exact ISR (96 kHz PWM / 4) */
        break;

    case VOX_DEV_SID:
        sid_synth_reset(&g_synth.sid);
        vox_exti_enable_line(7u, 1u, 0u, 1u);  /* PB7 SELIN falling (addr or data) */
        vox_exti_enable_line(12u, 0u, 0u, 1u); /* PA12 INIT falling (reset) */
        vox_pwm_set_irq_div(2u); /* 32 kHz exact ISR (96 kHz PWM / 3) */
        break;

    case VOX_DEV_AY:
        ay_synth_reset(&g_synth.ay);
        vox_exti_enable_line(7u, 1u, 0u, 1u);  /* PB7 SELIN falling (Chip 0) */
        vox_exti_enable_line(1u, 2u, 0u, 1u);  /* PF1 AUTOFEED falling (Chip 1) */
        vox_exti_enable_line(12u, 0u, 0u, 1u); /* PA12 INIT falling (DAC or reset) */
        vox_pwm_set_irq_div(2u); /* 32 kHz exact ISR (96 kHz PWM / 3) */
        break;

    default:
        vox_pwm_set_irq_div(1u);
        break;
    }
}

void vox_devices_init(vox_dev_id_t initial_dev) {
    /* Latch initial PF4 state so holding BOOT0 HIGH during ISP boot does not switch mode. */
    g_btn_state = (uint8_t)vox_button_pressed();
    g_btn_candidate = g_btn_state;
    vox_device_select(initial_dev);
}

static void drain_cmd_fifo(vox_dev_id_t dev) {
    /* Leave time for audio even when the host keeps writing. */
    for (unsigned n = 0; n < 16u && g_cmd_tail != g_cmd_head; ++n) {
        uint16_t word = g_cmd_fifo[g_cmd_tail];
        g_cmd_tail = (uint16_t)((g_cmd_tail + 1u) & CMD_FIFO_MASK);

        if (dev == VOX_DEV_OPL2) {
            if ((word & 0x0100u) == 0u) {
                g_opl2_addr = (uint8_t)(word & 0xFFu);
            } else {
                opl2_fast_write(&g_synth.opl2, g_opl2_addr, (uint8_t)(word & 0xFFu));
            }
        } else if (dev == VOX_DEV_TANDY) {
            tandy_synth_write(&g_synth.tandy, (uint8_t)(word & 0xFFu));
        } else if (dev == VOX_DEV_CMS) {
            uint8_t chip = (uint8_t)((word >> 9) & 1u);
            uint8_t is_addr = (uint8_t)((word >> 8) & 1u);
            cms_synth_write(&g_synth.cms, chip, is_addr, (uint8_t)(word & 0xFFu));
        } else if (dev == VOX_DEV_MIDI) {
            if ((word & 0x0100u) == 0u) {
                midi_synth_write_byte(&g_synth.midi, (uint8_t)(word & 0xFFu));
            } else {
                midi_synth_write_cmd(&g_synth.midi, (uint8_t)(word & 0xFFu));
            }
        } else if (dev == VOX_DEV_SID) {
            uint8_t tag = (uint8_t)((word >> 9) & 3u);
            uint8_t flag = (uint8_t)((word >> 8) & 1u);
            uint8_t val = (uint8_t)(word & 0xFFu);
            if (tag == 0u) {
                if (flag == 0u) {
                    g_synth.sid.reg_addr = val & 0x1Fu;
                } else {
                    sid_synth_write(&g_synth.sid, g_synth.sid.reg_addr, val);
                }
            } else if (flag != 0u) {
                sid_synth_reset(&g_synth.sid);
            }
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
    }
}

/* Check PCVX.COM even parity (R05 XOR-fold: 1 if even number of 1 bits, 0 if odd). */
static uint32_t pcvx_check_parity(uint8_t cmd) {
    uint32_t x = cmd;
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return (x & 1u) ^ 1u;
}

static uint32_t pcvx_seq_active(void) {
    return lpt_read_strobe() == 1u &&
           lpt_read_autofeed() == 0u &&
           lpt_read_init() == 1u &&
           lpt_read_selin() == 0u;
}

static uint32_t lpt_levels(void) {
    return lpt_read_data() | (lpt_read_strobe() << 8) | (lpt_read_autofeed() << 9) |
           (lpt_read_init() << 10) | (lpt_read_selin() << 11);
}

enum { ECHO_TIMEOUT_MS = 600u };

/* After 8 ms of quiet, any input change clocks out the previous levels.
 * Toggling the whole bus avoids dependence on one correctly wired clock pin. */
static void lpt_echo(uint32_t timeout_ms) {
    stop_device_irqs();
    PY32_TIM1->CCR3 = (g_vox_pwm_arr + 1u) >> 1;
    PY32_TIM3->CCR2 = (g_vox_pwm_arr + 1u) >> 1;
    const uint32_t ticks_ms = (g_vox_pwm_arr + 1u) * (PY32VOX_PWM_CARRIER_HZ / 1000u);
    uint32_t previous = lpt_levels(), sample = 0u, bit = 16u;
    uint32_t quiet = 0u, last = PY32_SYST_CVR;
    while (timeout_ms) {
        uint32_t now = PY32_SYST_CVR;
        if (((last - now) & 0xFFFFFFu) >= ticks_ms) {
            last = now;
            --timeout_ms;
            ++quiet;
        }
        uint32_t levels = lpt_levels();
        if (levels == previous) { continue; }
        /* Allow skew between GPIO ports and wires on a parallel transition. */
        vox_delay_us(2u);
        levels = lpt_levels();
        if (levels == previous) { continue; }
        if (quiet >= 8u) {
            sample = previous;
            bit = 0u;
        }
        quiet = 0u;
        previous = levels;
        if (bit < 16u) {
            lpt_set_ack(((sample | 0xA000u) >> bit) & 1u);
            lpt_set_busy(((sample | 0x3000u) >> bit) & 1u);
            if (++bit == 16u) { timeout_ms = ECHO_TIMEOUT_MS; }
        }
    }
    vox_device_select(g_active_dev);
}

extern void py32_enter_lpt_flash(void);

static void poll_mode_inputs(void) {
    /* Accept both press and release after 20 ms, independent of rendering load. */
    uint8_t pressed = (uint8_t)vox_button_pressed();
    if (pressed != g_btn_candidate) {
        g_btn_candidate = pressed;
        g_btn_since = PY32_SYST_CVR;
    } else if (pressed != g_btn_state || (pressed && g_hold_ticks)) {
        uint32_t elapsed = (g_btn_since - PY32_SYST_CVR) & 0xFFFFFFu;
        if (elapsed >= (g_vox_pwm_arr + 1u) * (PY32VOX_PWM_CARRIER_HZ / 50u)) {
            g_btn_since = PY32_SYST_CVR;
            if (pressed == g_btn_state) {
                if (--g_hold_ticks == 0u) { lpt_echo(12000u); }
            } else if (pressed) {
                g_btn_state = 1u;
                g_hold_ticks = 50u;
                vox_device_select((vox_dev_id_t)((g_active_dev + 1u) % VOX_DEV_COUNT));
            } else {
                g_btn_state = 0u;
                g_hold_ticks = 0u;
            }
        }
    }

    /* PCVX.COM LPT sequence: STROBE=1, AUTOFEED=0, INIT=1, SELIN=0. */
    if (pcvx_seq_active()) {
        if (!g_pcvx_armed) {
            vox_delay_us(50u);
            if (pcvx_seq_active()) {
                g_pcvx_armed = 1u;
                uint8_t cmd = lpt_read_data();
                if (cmd == 0xEBu) {
                    g_hold_ticks = 0u;
                    lpt_echo(ECHO_TIMEOUT_MS);
                } else if (cmd == 0xEDu) {
                    py32_enter_lpt_flash();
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

    if (dev == VOX_DEV_OPL2 || dev == VOX_DEV_MIDI) {
        /* Render OPL2 and MIDI in 16-sample blocks whenever 16 slots are free in audio FIFO. */
        uint8_t used = (uint8_t)((g_audio_head - g_audio_tail) & AUDIO_BUF_MASK);
        if ((PY32VOX_AUDIO_BUF_SIZE - 1u - used) >= OPL2F_BLOCK_SAMPLES) {
            int16_t blk_l[OPL2F_BLOCK_SAMPLES];
            int16_t blk_r[OPL2F_BLOCK_SAMPLES];
            if (dev == VOX_DEV_OPL2) {
                opl2_fast_render16(&g_synth.opl2, blk_l);
            } else {
                midi_synth_render16(&g_synth.midi, blk_l, blk_r);
            }
            uint8_t h = g_audio_head;
            for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
                int16_t right = (dev == VOX_DEV_OPL2) ? blk_l[i] : blk_r[i];
                g_audio[h] = stereo_frame(blk_l[i], right);
                h = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
            }
            g_audio_head = h;
        }
        return;
    }

    uint8_t h = g_audio_head;
    uint8_t next = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
    uint32_t max_burst = 8u;
    while (next != g_audio_tail && max_burst-- > 0u) {
        if (dev == VOX_DEV_TANDY || dev == VOX_DEV_SID) {
            int16_t s = (dev == VOX_DEV_TANDY)
                ? tandy_synth_sample(&g_synth.tandy)
                : sid_synth_sample(&g_synth.sid);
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
}

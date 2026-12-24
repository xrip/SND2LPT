#include <stdint.h>
#include "py32vox_devices.h"
#include "py32vox_hal.h"
#include "square_synth.h"
#include "opl2_fast.h"

/* Single shared SRAM union: only one synth engine is active at a time (~1.0 KB total). */
typedef union {
    tandy_synth_t tandy;
    cms_synth_t   cms;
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
static volatile uint16_t g_audio_l[PY32VOX_AUDIO_BUF_SIZE];
static volatile uint16_t g_audio_r[PY32VOX_AUDIO_BUF_SIZE];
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
static volatile uint8_t  g_dss_count;
static uint32_t          g_dss_phase;
static uint8_t           g_dss_sample = 0x80u;

/* Synth helper state. */
static uint8_t           g_opl2_addr;
static volatile uint8_t  g_tnd_ack_hold;

/* Mode switch debounce state (PF4 button + PCVX.COM LPT sequence). */
static uint8_t           g_btn_state;
static uint16_t          g_btn_hold_ticks;
static uint8_t           g_pcvx_armed;

#if PY32VOX_BENCH
static uint8_t           g_demo_on;
static uint32_t          g_demo_ticks;
static uint8_t           g_demo_step;
static uint32_t          g_demo_tone_phase;
static volatile uint32_t g_hwtest_tim1_ticks;
static volatile uint32_t g_hwtest_exti01_pr;
static volatile uint32_t g_hwtest_exti415_pr;
#endif

static const char *const k_dev_names[VOX_DEV_COUNT] = {
    "Covox",
    "Stereo-On-1",
    "FTL",
    "DSS",
    "OPL2LPT",
    "TNDLPT",
    "CMSLPT"
};

const char *vox_device_name(vox_dev_id_t dev) {
    return (dev < VOX_DEV_COUNT) ? k_dev_names[dev] : "?";
}

vox_dev_id_t vox_device_current(void) {
    return g_active_dev;
}

static inline uint16_t s16_to_u16(int16_t s) {
    return (uint16_t)((uint32_t)(int32_t)s + 32768u);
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
    /* Latch PA0..PA7 immediately on the single-cycle IOPORT bus before clearing PR. */
    uint8_t d = lpt_read_data();
    uint32_t pr = PY32_EXTI->PR & 0x3u;
    PY32_EXTI->PR = pr;
#if PY32VOX_BENCH
    g_hwtest_exti01_pr |= pr;
#endif
    /* EXTI0/1 are only enabled in Stereo-On-1: PF0=STROBE (R), PF1=AUTOFEED (L). */
    if (pr & (1u << 0)) {
        g_stereo_r = d;
    }
    if (pr & (1u << 1)) {
        g_stereo_l = d;
    }
}

__attribute__((section(".ramfunc")))
void EXTI4_15_IRQHandler(void) {
    /* Snapshot all LPT input ports on the single-cycle IOPORT bus before clearing PR. */
    uint32_t pa = PY32_GPIOA->IDR;
    uint32_t pf = PY32_GPIOF->IDR;
    uint32_t pb = PY32_GPIOB->IDR;
    uint32_t pr = PY32_EXTI->PR & 0xFFF0u;
    PY32_EXTI->PR = pr;
#if PY32VOX_BENCH
    g_hwtest_exti415_pr |= pr;
#endif
    uint8_t d = (uint8_t)(pa & 0xFFu);
    vox_dev_id_t dev = g_active_dev;

    if (pr & (1u << 12)) {
        /* PA12 = INIT falling edge for OPL2LPT, TNDLPT, and CMSLPT. */
        if (dev == VOX_DEV_OPL2) {
            cmd_fifo_push_isr((uint16_t)(((pf & 1u) << 8) | d));
        } else if (dev == VOX_DEV_TANDY) {
            if ((pf & 1u) == 0u) {
                cmd_fifo_push_isr((uint16_t)d);
                lpt_set_ack(0u);
                g_tnd_ack_hold = 2u; /* Hold ACK low ~21..42 us for TNDLPT detection. */
            }
        } else if (dev == VOX_DEV_CMS) {
            uint16_t is_addr = (uint16_t)(pf & 1u);
            if (pf & (1u << 1)) {
                cmd_fifo_push_isr((uint16_t)((0u << 9) | (is_addr << 8) | d));
            }
            if (pb & (1u << 7)) {
                cmd_fifo_push_isr((uint16_t)((1u << 9) | (is_addr << 8) | d));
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
            /* DSS latches D0..D7 on SELIN falling edge and sets ACK when 16-byte FIFO fills. */
            if (g_dss_count < DSS_FIFO_SIZE) {
                g_dss_fifo[g_dss_head] = d;
                g_dss_head = (uint8_t)((g_dss_head + 1u) & (DSS_FIFO_SIZE - 1u));
                g_dss_count++;
                if (g_dss_count >= DSS_FIFO_SIZE) {
                    lpt_set_ack(1u);
                }
            } else {
                lpt_set_ack(1u);
            }
        }
    }
}

__attribute__((section(".ramfunc")))
void TIM1_BRK_UP_TRG_COM_IRQHandler(void) {
    /* TIM1 enables only UIE. Clear SR directly in this leaf ISR. */
    PY32_TIM1->SR = 0u;
#if PY32VOX_BENCH
    g_hwtest_tim1_ticks++;
#endif
    vox_dev_id_t dev = g_active_dev;
    uint16_t out_l;
    uint16_t out_r;

    if (dev >= VOX_DEV_OPL2) {
        /* Synth devices (OPL2 @32 kHz, TNDLPT/CMSLPT @48 kHz) consume the audio ring buffer. */
        if (dev == VOX_DEV_TANDY && g_tnd_ack_hold > 0u) {
            if (--g_tnd_ack_hold == 0u && lpt_read_init()) {
                lpt_set_ack(1u);
            } else if (g_tnd_ack_hold == 0u) {
                g_tnd_ack_hold = 1u;
            }
        }
        uint8_t tail = g_audio_tail;
        if (tail == g_audio_head) {
            return;
        }
        out_l = g_audio_l[tail];
        out_r = g_audio_r[tail];
        g_audio_tail = (uint8_t)((tail + 1u) & AUDIO_BUF_MASK);
    } else if (dev == VOX_DEV_COVOX || dev == VOX_DEV_FTL) {
        /* 96 kHz direct DAC with 3-sample median glitch filter. */
#if PY32VOX_BENCH
        if (g_demo_on) {
            g_demo_tone_phase += 0x01300000u;
            out_l = (g_demo_tone_phase & 0x80000000u) ? 0xA000u : 0x6000u;
            out_r = out_l;
        } else
#endif
        {
            uint32_t s1 = lpt_read_data();
            uint32_t s2 = lpt_read_data();
            uint32_t s3 = lpt_read_data();
            uint32_t m = median3_u8(s1, s2, s3);
            out_l = (m == 0u) ? 0x8000u : (uint16_t)(m << 8);
            out_r = out_l;
        }
    } else if (dev == VOX_DEV_STEREO) {
        /* 96 kHz stereo latched DAC. */
#if PY32VOX_BENCH
        if (g_demo_on) {
            g_demo_tone_phase += 0x01300000u;
            out_l = (g_demo_tone_phase & 0x80000000u) ? 0xA000u : 0x6000u;
            out_r = (g_demo_tone_phase & 0x40000000u) ? 0xA000u : 0x6000u;
        } else
#endif
        {
            out_l = (uint16_t)((uint32_t)g_stereo_l << 8);
            out_r = (uint16_t)((uint32_t)g_stereo_r << 8);
        }
    } else {
        /* VOX_DEV_DSS: 48 kHz ISR stepping an exact 7.000 kHz DSS FIFO pop accumulator. */
        g_dss_phase += 7000u;
        if (g_dss_phase >= PY32VOX_SYNTH_RATE_HZ) {
            g_dss_phase -= PY32VOX_SYNTH_RATE_HZ;
            if (g_dss_count > 0u) {
                uint8_t was_full = (g_dss_count >= DSS_FIFO_SIZE);
                g_dss_sample = g_dss_fifo[g_dss_tail];
                g_dss_tail = (uint8_t)((g_dss_tail + 1u) & (DSS_FIFO_SIZE - 1u));
                g_dss_count--;
                if (was_full) {
                    lpt_set_ack(0u);
                }
            } else {
                g_dss_sample = 0x80u;
            }
        }
        out_l = (uint16_t)((uint32_t)g_dss_sample << 8);
        out_r = out_l;
    }

    pwm_write_inline(out_l, out_r);
}

/* ---------------- Device Lifecycle & Main-Loop Synthesis ---------------- */

void vox_device_select(vox_dev_id_t dev) {
    if (dev >= VOX_DEV_COUNT) {
        dev = VOX_DEV_COVOX;
    }

    vox_exti_disable_all();
    PY32_TIM1->DIER &= ~1u;

    g_active_dev = dev;
    g_cmd_head = 0u;
    g_cmd_tail = 0u;
    g_audio_head = 0u;
    g_audio_tail = 0u;
    g_dss_head = 0u;
    g_dss_tail = 0u;
    g_dss_count = 0u;
    g_dss_phase = 0u;
    g_dss_sample = 0x80u;
    g_stereo_l = 0x80u;
    g_stereo_r = 0x80u;
    g_opl2_addr = 0u;
    g_tnd_ack_hold = 0u;

    lpt_set_ack(0u);
    lpt_set_busy(0u);

    switch (dev) {
    case VOX_DEV_COVOX:
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_STEREO:
        lpt_set_busy((PY32_GPIOA->IDR >> 7) & 1u);
        vox_exti_enable_line(0u, 2u, 0u, 1u); /* PF0 STROBE falling   */
        vox_exti_enable_line(1u, 2u, 0u, 1u); /* PF1 AUTOFEED falling */
        vox_exti_enable_line(7u, 0u, 1u, 1u); /* PA7 D7 both edges    */
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_FTL:
        lpt_set_busy(lpt_read_selin());
        vox_exti_enable_line(7u, 1u, 1u, 1u); /* PB7 SELIN both edges */
        vox_pwm_set_irq_div(0u); /* 96 kHz ISR */
        break;

    case VOX_DEV_DSS:
        vox_exti_enable_line(7u, 1u, 0u, 1u); /* PB7 SELIN falling */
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
        vox_exti_enable_line(12u, 0u, 0u, 1u); /* PA12 INIT falling */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    case VOX_DEV_CMS:
        cms_synth_reset(&g_synth.cms);
        vox_exti_enable_line(12u, 0u, 0u, 1u); /* PA12 INIT falling */
        vox_pwm_set_irq_div(1u); /* 48 kHz ISR */
        break;

    default:
        vox_pwm_set_irq_div(1u);
        break;
    }

    PY32_TIM1->DIER |= 1u;
}

void vox_devices_init(vox_dev_id_t initial_dev) {
    /* Latch initial PF4 state so holding BOOT0 HIGH during ISP boot does not switch mode. */
    g_btn_state = (uint8_t)vox_button_pressed();
    g_btn_hold_ticks = 0u;
    vox_device_select(initial_dev);
}

static void drain_cmd_fifo(vox_dev_id_t dev) {
    while (g_cmd_tail != g_cmd_head) {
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

static void poll_mode_inputs(void) {
    /* 1. Hardware mode button on PF4 (active HIGH -> cycle 0..6 on press). */
    if (vox_button_pressed()) {
        if (!g_btn_state && ++g_btn_hold_ticks > 800u) {
            g_btn_state = 1u;
            vox_dev_id_t next = (vox_dev_id_t)((g_active_dev + 1u) % VOX_DEV_COUNT);
            vox_device_select(next);
        }
    } else {
        g_btn_state = 0u;
        g_btn_hold_ticks = 0u;
    }

    /* 2. PCVX.COM LPT sequence: STROBE=1, AUTOFEED=0, INIT=1, SELIN=0. */
    if (pcvx_seq_active()) {
        if (!g_pcvx_armed) {
            vox_delay_us(50u);
            if (pcvx_seq_active()) {
                g_pcvx_armed = 1u;
                uint8_t cmd = lpt_read_data();
                if (pcvx_check_parity(cmd) && (cmd >> 6) == 3u) {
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

#if PY32VOX_BENCH
static void demo_play_note(vox_dev_id_t dev, uint8_t step) {
    static const uint16_t k_opl_fnum[4] = { 0x16Bu, 0x1B0u, 0x202u, 0x2AEu };
    static const uint16_t k_tnd_div[4]  = { 428u, 340u, 286u, 214u };
    static const uint8_t  k_saa_freq[4] = { 32u, 113u, 179u, 240u };

    if (dev == VOX_DEV_OPL2) {
        /* 2-op FM electric piano patch on channel 0. */
        opl2_fast_write(&g_synth.opl2, 0x20u, 0x01u);
        opl2_fast_write(&g_synth.opl2, 0x40u, 0x10u);
        opl2_fast_write(&g_synth.opl2, 0x60u, 0xF2u);
        opl2_fast_write(&g_synth.opl2, 0x80u, 0x77u);
        opl2_fast_write(&g_synth.opl2, 0x23u, 0x01u);
        opl2_fast_write(&g_synth.opl2, 0x43u, 0x00u);
        opl2_fast_write(&g_synth.opl2, 0x63u, 0xF2u);
        opl2_fast_write(&g_synth.opl2, 0x83u, 0x77u);
        opl2_fast_write(&g_synth.opl2, 0xC0u, 0x04u);
        uint16_t fn = k_opl_fnum[step & 3u];
        opl2_fast_write(&g_synth.opl2, 0xB0u, 0x00u);
        opl2_fast_write(&g_synth.opl2, 0xA0u, (uint8_t)(fn & 0xFFu));
        opl2_fast_write(&g_synth.opl2, 0xB0u, (uint8_t)(0x30u | ((fn >> 8) & 3u)));
    } else if (dev == VOX_DEV_TANDY) {
        uint16_t d = k_tnd_div[step & 3u];
        tandy_synth_write(&g_synth.tandy, (uint8_t)(0x80u | (d & 0x0Fu)));
        tandy_synth_write(&g_synth.tandy, (uint8_t)((d >> 4) & 0x3Fu));
        tandy_synth_write(&g_synth.tandy, 0x92u);
    } else if (dev == VOX_DEV_CMS) {
        uint8_t f = k_saa_freq[step & 3u];
        cms_synth_write(&g_synth.cms, 0u, 1u, 0x1Cu);
        cms_synth_write(&g_synth.cms, 0u, 0u, 0x01u);
        cms_synth_write(&g_synth.cms, 0u, 1u, 0x14u);
        cms_synth_write(&g_synth.cms, 0u, 0u, 0x01u);
        cms_synth_write(&g_synth.cms, 0u, 1u, 0x00u);
        cms_synth_write(&g_synth.cms, 0u, 0u, (step & 1u) ? 0xF4u : 0x4Fu);
        cms_synth_write(&g_synth.cms, 0u, 1u, 0x10u);
        cms_synth_write(&g_synth.cms, 0u, 0u, 0x04u);
        cms_synth_write(&g_synth.cms, 0u, 1u, 0x08u);
        cms_synth_write(&g_synth.cms, 0u, 0u, f);
    }
}

void vox_bench_toggle_demo(void) {
    g_demo_on ^= 1u;
    g_demo_ticks = 0u;
    g_demo_step = 0u;
    uart_puts(g_demo_on ? "\r\nDEMO ON\r\n" : "\r\nDEMO OFF\r\n");
    if (!g_demo_on) {
        vox_device_select(g_active_dev);
    } else {
        demo_play_note(g_active_dev, 0u);
    }
}

static void print_bench_row(const char *label, uint32_t total_cycles, uint32_t samples) {
    uint32_t cyc = total_cycles / samples;
    uint32_t max_hz = (cyc > 0u) ? (vox_sysclk_hz() / cyc) : 0u;
    uint32_t pct48 = (cyc * 100u) / (vox_sysclk_hz() / 48000u);
    uint32_t pct32 = (cyc * 100u) / (vox_sysclk_hz() / 32000u);
    uart_puts("  ");
    uart_puts(label);
    uart_puts(": ");
    uart_put_u32(cyc);
    uart_puts(" cyc/smpl | max ");
    uart_put_u32(max_hz / 1000u);
    uart_puts(".");
    uart_put_u32((max_hz % 1000u) / 100u);
    uart_puts(" kHz | ");
    uart_put_u32(pct48);
    uart_puts("% @48k / ");
    uart_put_u32(pct32);
    uart_puts("% @32k\r\n");
}

static void setup_opl2_channels(uint32_t n_ch) {
    static const uint8_t op_off[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
    opl2_fast_reset(&g_synth.opl2);
    opl2_fast_write(&g_synth.opl2, 0x01u, 0x20u); /* Enable waveforms */
    for (uint32_t ch = 0u; ch < n_ch && ch < 9u; ++ch) {
        uint8_t m = op_off[ch];
        uint8_t c = (uint8_t)(m + 3u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x20u + m), 0x21u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x40u + m), 0x10u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x60u + m), 0xF4u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x80u + m), 0x55u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x20u + c), 0x21u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x40u + c), 0x00u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x60u + c), 0xF4u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0x80u + c), 0x55u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0xC0u + ch), 0x06u);
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0xA0u + ch), (uint8_t)(0x60u + ch * 16u));
        opl2_fast_write(&g_synth.opl2, (uint8_t)(0xB0u + ch), 0x31u);
    }
    /* Advance past initial attack into active sustaining FM. */
    int16_t tmp[OPL2F_BLOCK_SAMPLES];
    for (uint32_t i = 0u; i < 4u; ++i) {
        opl2_fast_render16(&g_synth.opl2, tmp);
    }
}

void vox_bench_run_all(void) {
    vox_dev_id_t saved = g_active_dev;
    PY32_TIM1->DIER &= ~1u;
    vox_exti_disable_all();

    uart_puts("\r\n=== PY32F003 Synth Benchmark (SYSCLK=");
    uart_put_u32(vox_sysclk_hz() / 1000000u);
    uart_puts(" MHz) ===\r\n");

    /* 1. Tandy SN76489 (all 4 voices active). */
    tandy_synth_reset(&g_synth.tandy);
    tandy_synth_write(&g_synth.tandy, 0x8Au); tandy_synth_write(&g_synth.tandy, 0x10u); tandy_synth_write(&g_synth.tandy, 0x90u);
    tandy_synth_write(&g_synth.tandy, 0xAAu); tandy_synth_write(&g_synth.tandy, 0x0Cu); tandy_synth_write(&g_synth.tandy, 0xB0u);
    tandy_synth_write(&g_synth.tandy, 0xCAu); tandy_synth_write(&g_synth.tandy, 0x08u); tandy_synth_write(&g_synth.tandy, 0xD0u);
    tandy_synth_write(&g_synth.tandy, 0xE5u); tandy_synth_write(&g_synth.tandy, 0xF0u);
    uint32_t acc = 0u;
    volatile int16_t sink = 0;
    for (uint32_t i = 0u; i < 256u; ++i) {
        uint16_t t0 = vox_cycles_now();
        sink = tandy_synth_sample(&g_synth.tandy);
        acc += (uint16_t)(vox_cycles_now() - t0);
    }
    print_bench_row("TNDLPT 4ch ", acc, 256u);

    /* 2. CMS 2x SAA1099 (all 12 voices + 2 noise + envelopes active). */
    cms_synth_reset(&g_synth.cms);
    for (uint8_t c = 0u; c < 2u; ++c) {
        cms_synth_write(&g_synth.cms, c, 1u, 0x1Cu); cms_synth_write(&g_synth.cms, c, 0u, 0x01u);
        cms_synth_write(&g_synth.cms, c, 1u, 0x14u); cms_synth_write(&g_synth.cms, c, 0u, 0x3Fu);
        cms_synth_write(&g_synth.cms, c, 1u, 0x15u); cms_synth_write(&g_synth.cms, c, 0u, 0x09u);
        cms_synth_write(&g_synth.cms, c, 1u, 0x18u); cms_synth_write(&g_synth.cms, c, 0u, 0x86u);
        cms_synth_write(&g_synth.cms, c, 1u, 0x19u); cms_synth_write(&g_synth.cms, c, 0u, 0x86u);
        for (uint8_t v = 0u; v < 6u; ++v) {
            cms_synth_write(&g_synth.cms, c, 1u, v); cms_synth_write(&g_synth.cms, c, 0u, 0xFFu);
            cms_synth_write(&g_synth.cms, c, 1u, (uint8_t)(0x08u + v)); cms_synth_write(&g_synth.cms, c, 0u, (uint8_t)(40u + v * 30u));
        }
    }
    acc = 0u;
    int16_t sl = 0, sr = 0;
    for (uint32_t i = 0u; i < 256u; ++i) {
        uint16_t t0 = vox_cycles_now();
        cms_synth_sample(&g_synth.cms, &sl, &sr);
        acc += (uint16_t)(vox_cycles_now() - t0);
    }
    sink = (int16_t)(sl ^ sr);
    print_bench_row("CMSLPT 12ch", acc, 256u);

    /* 3. Block-rendered Cortex-M0+ OPL2 (.ramfunc, 0, 1, 4, and all 9 FM channels active). */
    static const uint32_t k_ch_counts[4] = { 0u, 1u, 4u, 9u };
    static const char *const k_opl_lbl[4] = { "OPL2  0ch  ", "OPL2  1ch  ", "OPL2  4ch  ", "OPL2  9ch  " };
    for (uint32_t k = 0u; k < 4u; ++k) {
        setup_opl2_channels(k_ch_counts[k]);
        acc = 0u;
        int16_t blk[OPL2F_BLOCK_SAMPLES];
        for (uint32_t i = 0u; i < 8u; ++i) {
            uint16_t t0 = vox_cycles_now();
            opl2_fast_render16(&g_synth.opl2, blk);
            acc += (uint16_t)(vox_cycles_now() - t0);
        }
        sink ^= blk[0];
        print_bench_row(k_opl_lbl[k], acc, 8u * OPL2F_BLOCK_SAMPLES);
    }
    (void)sink;

    uart_puts("=========================================\r\n");
    vox_device_select(saved);
}

static void hw_set_pupd(py32_gpio_t *port, uint32_t pin, uint32_t pupd) {
    uint32_t sh = pin * 2u;
    port->PUPDR = (port->PUPDR & ~(3u << sh)) | (pupd << sh);
}

static void hw_set_af_only(py32_gpio_t *port, uint32_t pin, uint32_t af) {
    if (pin < 8u) {
        uint32_t ash = pin * 4u;
        port->AFRL = (port->AFRL & ~(0xFu << ash)) | (af << ash);
    } else {
        uint32_t ash = (pin - 8u) * 4u;
        port->AFRH = (port->AFRH & ~(0xFu << ash)) | (af << ash);
    }
}

static uint32_t hw_test_pwm_pin(py32_gpio_t *port, uint32_t pin,
                                volatile uint32_t *ccr, uint32_t arr, uint32_t af) {
    hw_set_af_only(port, pin, af);

    /* Force 0% duty against pull-up: timer must drive LOW. */
    hw_set_pupd(port, pin, 1u);
    *ccr = 0u;
    vox_delay_us(40u);
    uint32_t low_ok = 1u;
    for (uint32_t i = 0u; i < 64u; ++i) {
        if ((port->IDR >> pin) & 1u) {
            low_ok = 0u;
            break;
        }
    }

    /* Force 100% duty against pull-down: timer must drive HIGH. */
    hw_set_pupd(port, pin, 2u);
    *ccr = arr + 1u;
    vox_delay_us(40u);
    uint32_t high_ok = 1u;
    for (uint32_t i = 0u; i < 64u; ++i) {
        if (((port->IDR >> pin) & 1u) == 0u) {
            high_ok = 0u;
            break;
        }
    }

    /* Force 50% duty with no pull: pad must toggle both LOW and HIGH. */
    hw_set_pupd(port, pin, 0u);
    *ccr = (arr + 1u) >> 1;
    vox_delay_us(40u);
    uint32_t saw0 = 0u, saw1 = 0u;
    for (uint32_t i = 0u; i < 200u; ++i) {
        if ((port->IDR >> pin) & 1u) {
            saw1 = 1u;
        } else {
            saw0 = 1u;
        }
        if (saw0 && saw1) {
            break;
        }
    }
    return low_ok && high_ok && saw0 && saw1;
}

static uint32_t hw_check_pwm_channel(const char *label, py32_gpio_t *port, uint32_t pin,
                                     volatile uint32_t *ccr, uint32_t arr) {
    uint32_t orig_af = (port->AFRL >> (pin * 4u)) & 0xFu;
    uint32_t ok = hw_test_pwm_pin(port, pin, ccr, arr, orig_af);
    uart_puts("  ");
    uart_puts(label);
    uart_puts(" AF=");
    uart_put_u32(orig_af);
    uart_puts(ok ? ": PASS\r\n" : ": FAIL -> scan AFs:");
    if (!ok) {
        for (uint32_t af = 0u; af < 16u; ++af) {
            if (hw_test_pwm_pin(port, pin, ccr, arr, af)) {
                uart_puts(" AF");
                uart_put_u32(af);
            }
        }
        uart_puts("\r\n");
    }
    hw_set_af_only(port, pin, orig_af);
    return ok;
}

static void hw_print_result(const char *label, uint32_t ok) {
    uart_puts("  ");
    uart_puts(label);
    uart_puts(ok ? ": PASS\r\n" : ": FAIL\r\n");
}

void vox_bench_hw_test(void) {
    vox_dev_id_t saved = g_active_dev;
    uint32_t fails = 0u;

    PY32_TIM1->DIER &= ~1u;
    vox_exti_disable_all();

    uart_puts("\r\n=== PY32F003F18P6TU Live Hardware Verification ===\r\n");

    /* 1. Bonded GPIO input pins: pull-up must read 1, pull-down must read 0. */
    static const struct {
        const char *name;
        py32_gpio_t *port;
        uint8_t pin;
        uint8_t orig_pupd;
    } k_in_pins[] = {
        { "PA0  (D0,   pin19)", PY32_GPIOA,  0u, 0u },
        { "PA1  (D1,   pin20)", PY32_GPIOA,  1u, 0u },
        { "PA4  (D4,   pin3 )", PY32_GPIOA,  4u, 0u },
        { "PA5  (D5,   pin4 )", PY32_GPIOA,  5u, 0u },
        { "PA6  (D6,   pin5 )", PY32_GPIOA,  6u, 0u },
        { "PA7  (D7,   pin6 )", PY32_GPIOA,  7u, 0u },
        { "PA12 (INIT, pin8 )", PY32_GPIOA, 12u, 1u },
        { "PB7  (SELIN,pin14)", PY32_GPIOB,  7u, 1u },
        { "PF0  (STRB, pin16)", PY32_GPIOF,  0u, 1u },
        { "PF1  (AFD,  pin17)", PY32_GPIOF,  1u, 1u },
    };
    uart_puts("[1] GPIO Inputs (PU=1 / PD=0):\r\n");
    uart_puts("  PA2/PA3 (D2/D3, pin1/2): PASS (active UART1 AF1)\r\n");
    for (uint32_t i = 0u; i < sizeof(k_in_pins) / sizeof(k_in_pins[0]); ++i) {
        py32_gpio_t *p = k_in_pins[i].port;
        uint32_t pin = k_in_pins[i].pin;
        hw_set_pupd(p, pin, 1u);
        vox_delay_us(30u);
        uint32_t v_hi = (p->IDR >> pin) & 1u;
        hw_set_pupd(p, pin, 2u);
        vox_delay_us(30u);
        uint32_t v_lo = (p->IDR >> pin) & 1u;
        hw_set_pupd(p, pin, k_in_pins[i].orig_pupd);
        uint32_t ok = (v_hi == 1u && v_lo == 0u);
        if (!ok) {
            fails++;
        }
        uart_puts("  ");
        uart_puts(k_in_pins[i].name);
        uart_puts(": PU=");
        uart_put_u32(v_hi);
        uart_puts(" PD=");
        uart_put_u32(v_lo);
        uart_puts(ok ? " PASS\r\n" : " FAIL\r\n");
    }
    uart_puts("  PF4  (BTN/BOOT0, pin15): IDR=");
    uart_put_u32(vox_button_pressed());
    uart_puts(" (1 expected with BOOT0 jumper)\r\n");

    /* 2. Status outputs on SWD pins PA13 (ACK) and PA14 (BUSY/PE). */
    uart_puts("[2] GPIO Outputs (SWD release + BSRR readback):\r\n");
    lpt_set_ack(1u); vox_delay_us(10u); uint32_t a1 = (PY32_GPIOA->IDR >> 13) & 1u;
    lpt_set_ack(0u); vox_delay_us(10u); uint32_t a0 = (PY32_GPIOA->IDR >> 13) & 1u;
    uint32_t ack_ok = (a1 == 1u && a0 == 0u);
    if (!ack_ok) { fails++; }
    hw_print_result("PA13 (ACK,  pin10)", ack_ok);

    lpt_set_busy(1u); vox_delay_us(10u); uint32_t b1 = (PY32_GPIOA->IDR >> 14) & 1u;
    lpt_set_busy(0u); vox_delay_us(10u); uint32_t b0 = (PY32_GPIOA->IDR >> 14) & 1u;
    uint32_t busy_ok = (b1 == 1u && b0 == 0u);
    if (!busy_ok) { fails++; }
    hw_print_result("PA14 (BUSY, pin11)", busy_ok);

    /* 3. Stereo PWM outputs: verify current AF and scan AF0..AF15 on PB6 and PB5. */
    uart_puts("[3] Stereo PWM Outputs (0% / 100% / 50% pad readback):\r\n");
    if (!hw_check_pwm_channel("PB6 (TIM1_CH3, pin13)", PY32_GPIOB, 6u, &PY32_TIM1->CCR3, PY32_TIM1->ARR)) {
        fails++;
    }
    if (!hw_check_pwm_channel("PB5 (TIM3_CH2, pin12)", PY32_GPIOB, 5u, &PY32_TIM3->CCR2, PY32_TIM3->ARR)) {
        fails++;
    }

    /* 4. TIM1 Update IRQ rate verification against 48 MHz TIM14. */
    uart_puts("[4] TIM1 Update IRQ Rate (48 MHz TIM14 ticks/IRQ):\r\n");
    g_active_dev = VOX_DEV_COVOX;
    static const uint8_t k_rcr[3] = { 0u, 1u, 2u };
    static const uint32_t k_exp_cyc[3] = { 500u, 1000u, 1500u };
    static const char *const k_rate_lbl[3] = { "RCR=0 (96 kHz)", "RCR=1 (48 kHz)", "RCR=2 (32 kHz)" };
    for (uint32_t k = 0u; k < 3u; ++k) {
        vox_pwm_set_irq_div(k_rcr[k]);
        uint32_t t_start = g_hwtest_tim1_ticks;
        while (g_hwtest_tim1_ticks == t_start) {
        }
        uint16_t c0 = vox_cycles_now();
        uint32_t target = g_hwtest_tim1_ticks + 32u;
        while (g_hwtest_tim1_ticks < target) {
        }
        uint16_t dt = (uint16_t)(vox_cycles_now() - c0);
        uint32_t avg = dt / 32u;
        uint32_t diff = (avg > k_exp_cyc[k]) ? (avg - k_exp_cyc[k]) : (k_exp_cyc[k] - avg);
        uint32_t ok = (diff <= 4u);
        if (!ok) { fails++; }
        uart_puts("  ");
        uart_puts(k_rate_lbl[k]);
        uart_puts(": ");
        uart_put_u32(avg);
        uart_puts(" cyc (exp ");
        uart_put_u32(k_exp_cyc[k]);
        uart_puts(ok ? ") PASS\r\n" : ") FAIL\r\n");
    }
    PY32_TIM1->DIER &= ~1u;

    /* 5. Live EXTI edge tests using physical pull-up <-> pull-down pad edges. */
    uart_puts("[5] EXTI Interrupts & Device Routing (real pad edges):\r\n");

    /* 5a. Stereo-On-1: PF0 (EXTI0), PF1 (EXTI1), PA7 (EXTI7 port A -> PA14 BUSY). */
    hw_set_pupd(PY32_GPIOF, 0u, 1u);
    hw_set_pupd(PY32_GPIOF, 1u, 1u);
    hw_set_pupd(PY32_GPIOA, 7u, 1u);
    vox_delay_us(30u);
    vox_device_select(VOX_DEV_STEREO);
    PY32_TIM1->DIER &= ~1u;
    g_hwtest_exti01_pr = 0u;
    g_hwtest_exti415_pr = 0u;

    hw_set_pupd(PY32_GPIOF, 0u, 2u); vox_delay_us(30u); hw_set_pupd(PY32_GPIOF, 0u, 1u);
    uint32_t exti0_ok = ((g_hwtest_exti01_pr & (1u << 0)) != 0u);
    if (!exti0_ok) { fails++; }
    hw_print_result("EXTI0  PF0  (STROBE fall)", exti0_ok);

    hw_set_pupd(PY32_GPIOF, 1u, 2u); vox_delay_us(30u); hw_set_pupd(PY32_GPIOF, 1u, 1u);
    uint32_t exti1_ok = ((g_hwtest_exti01_pr & (1u << 1)) != 0u);
    if (!exti1_ok) { fails++; }
    hw_print_result("EXTI1  PF1  (AFD    fall)", exti1_ok);

    hw_set_pupd(PY32_GPIOA, 7u, 2u); vox_delay_us(30u);
    uint32_t busy_lo = (PY32_GPIOA->IDR >> 14) & 1u;
    hw_set_pupd(PY32_GPIOA, 7u, 1u); vox_delay_us(30u);
    uint32_t busy_hi = (PY32_GPIOA->IDR >> 14) & 1u;
    hw_set_pupd(PY32_GPIOA, 7u, 0u);
    uint32_t exti7a_ok = ((g_hwtest_exti415_pr & (1u << 7)) != 0u) && (busy_lo == 0u) && (busy_hi == 1u);
    if (!exti7a_ok) { fails++; }
    hw_print_result("EXTI7A PA7  (D7 -> PA14)", exti7a_ok);

    /* 5b. FTL: PB7 (EXTI7 port B -> PA14 PE). */
    hw_set_pupd(PY32_GPIOB, 7u, 1u);
    vox_delay_us(30u);
    vox_device_select(VOX_DEV_FTL);
    PY32_TIM1->DIER &= ~1u;
    g_hwtest_exti415_pr = 0u;
    hw_set_pupd(PY32_GPIOB, 7u, 2u); vox_delay_us(30u);
    uint32_t pe_lo = (PY32_GPIOA->IDR >> 14) & 1u;
    hw_set_pupd(PY32_GPIOB, 7u, 1u); vox_delay_us(30u);
    uint32_t pe_hi = (PY32_GPIOA->IDR >> 14) & 1u;
    uint32_t exti7b_ok = ((g_hwtest_exti415_pr & (1u << 7)) != 0u) && (pe_lo == 0u) && (pe_hi == 1u);
    if (!exti7b_ok) { fails++; }
    hw_print_result("EXTI7B PB7  (SELIN->PA14)", exti7b_ok);

    /* 5c. DSS: PB7 (EXTI7 port B falling -> FIFO count + PA13 ACK at 16). */
    vox_device_select(VOX_DEV_DSS);
    PY32_TIM1->DIER &= ~1u;
    for (uint32_t n = 0u; n < DSS_FIFO_SIZE; ++n) {
        hw_set_pupd(PY32_GPIOB, 7u, 2u); vox_delay_us(20u);
        hw_set_pupd(PY32_GPIOB, 7u, 1u); vox_delay_us(20u);
    }
    uint32_t dss_ok = (g_dss_count == DSS_FIFO_SIZE) && (((PY32_GPIOA->IDR >> 13) & 1u) == 1u);
    if (!dss_ok) { fails++; }
    hw_print_result("EXTI7B PB7  (DSS 16->ACK)", dss_ok);

    /* 5d. OPL2: PA12 (EXTI12 falling -> cmd FIFO push). */
    hw_set_pupd(PY32_GPIOA, 12u, 1u);
    vox_delay_us(30u);
    vox_device_select(VOX_DEV_OPL2);
    PY32_TIM1->DIER &= ~1u;
    g_hwtest_exti415_pr = 0u;
    hw_set_pupd(PY32_GPIOA, 12u, 2u); vox_delay_us(30u);
    hw_set_pupd(PY32_GPIOA, 12u, 1u); vox_delay_us(30u);
    uint32_t exti12_ok = ((g_hwtest_exti415_pr & (1u << 12)) != 0u) && (g_cmd_head == 1u);
    if (!exti12_ok) { fails++; }
    hw_print_result("EXTI12 PA12 (INIT->FIFO)", exti12_ok);

    uart_puts("==================================================\r\n");
    uart_puts("TOTAL FAILURES: ");
    uart_put_u32(fails);
    uart_puts("\r\n");

    vox_device_select(saved);
}
#endif

void vox_device_poll(void) {
    poll_mode_inputs();

    vox_dev_id_t dev = g_active_dev;
    if (dev < VOX_DEV_OPL2) {
        return;
    }

    drain_cmd_fifo(dev);

    if (dev == VOX_DEV_OPL2) {
        /* Render OPL2 in 16-sample blocks whenever at least 16 slots are free in audio FIFO. */
        uint8_t used = (uint8_t)((g_audio_head - g_audio_tail) & AUDIO_BUF_MASK);
        if ((PY32VOX_AUDIO_BUF_SIZE - 1u - used) >= OPL2F_BLOCK_SAMPLES) {
            int16_t blk[OPL2F_BLOCK_SAMPLES];
            opl2_fast_render16(&g_synth.opl2, blk);
            uint8_t h = g_audio_head;
            for (uint32_t i = 0u; i < OPL2F_BLOCK_SAMPLES; ++i) {
                uint16_t u = s16_to_u16(blk[i]);
                g_audio_l[h] = u;
                g_audio_r[h] = u;
                h = (uint8_t)((h + 1u) & AUDIO_BUF_MASK);
            }
            g_audio_head = h;
#if PY32VOX_BENCH
            if (g_demo_on) {
                g_demo_ticks += OPL2F_BLOCK_SAMPLES;
                if (g_demo_ticks >= 12000u) {
                    g_demo_ticks = 0u;
                    demo_play_note(dev, ++g_demo_step);
                }
            }
#endif
        }
        return;
    }

    uint8_t next = (uint8_t)((g_audio_head + 1u) & AUDIO_BUF_MASK);
    uint32_t max_burst = 8u;
    while (next != g_audio_tail && max_burst-- > 0u) {
        drain_cmd_fifo(dev);
        if (dev == VOX_DEV_TANDY) {
            int16_t s = tandy_synth_sample(&g_synth.tandy);
            uint16_t u = s16_to_u16(s);
            g_audio_l[g_audio_head] = u;
            g_audio_r[g_audio_head] = u;
        } else if (dev == VOX_DEV_CMS) {
            int16_t l = 0, r = 0;
            cms_synth_sample(&g_synth.cms, &l, &r);
            g_audio_l[g_audio_head] = s16_to_u16(l);
            g_audio_r[g_audio_head] = s16_to_u16(r);
        }
        g_audio_head = next;
        next = (uint8_t)((g_audio_head + 1u) & AUDIO_BUF_MASK);

#if PY32VOX_BENCH
        if (g_demo_on && ++g_demo_ticks >= 12000u) {
            g_demo_ticks = 0u;
            demo_play_note(dev, ++g_demo_step);
        }
#endif
    }
}

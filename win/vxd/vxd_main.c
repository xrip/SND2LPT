/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Ring-0 VxD logic: port trapping (Win3.1/95/98), PCVX switching, Wave IRQ8/DSS, API. */
#include "../common/snd2lpt_core.h"

/* Assembly helpers from vxd_entry.asm. */
extern s2l_u32 vxd_get_vmm_version(void);
extern int     vxd_install_io_handler(s2l_u32 port);
extern void    vxd_remove_io_handler(s2l_u32 port);
extern void    vxd_enable_trapping(s2l_u32 port);
extern void    vxd_disable_trapping(s2l_u32 port);
extern s2l_u32 vxd_set_timeout(s2l_u32 ms, s2l_u32 which);
extern void    vxd_cancel_timeout(s2l_u32 handle);
extern s2l_u32 vxd_get_profile_hex(const char *sect, const char *key, s2l_u32 defval);
extern s2l_u32 vxd_get_profile_dec(const char *sect, const char *key, s2l_u32 defval);
extern s2l_u32 vxd_get_profile_bool(const char *sect, const char *key, s2l_u32 defval);
extern s2l_u32 vxd_vpicd_virt_irq8(void);
extern s2l_u32 vxd_vpicd_virt_irq9(void);
extern void    vxd_vpicd_request(s2l_u32 handle, s2l_u32 vm, int high);
extern s2l_u32 vxd_dos_vm(void);
extern s2l_u32 vxd_time_ms(void);
extern void    vxd_vpicd_mask(s2l_u32 handle);
extern void    vxd_vpicd_unmask(s2l_u32 handle);
extern void    vxd_vpicd_unhook(s2l_u32 handle);
extern void    vxd_vtd_begin_min(s2l_u32 ms);
extern void    vxd_vtd_end_min(s2l_u32 ms);
extern s2l_u32 vxd_inb(s2l_u32 port);
extern void    vxd_outb(s2l_u32 port, s2l_u32 val);
extern s2l_u32 vxd_pushf_cli(void);
extern void    vxd_popf(s2l_u32 flags);

#define MAX_REG_PORTS 72u /* Non-overlapping chip ranges, including SID ENT. */
#define SWITCH_DELAY_MS 60u

static snd2lpt_core_t   g_core;
static snd2lpt_config_t g_cfg;
static s2l_u16 g_vmm_ver;
static s2l_u16 g_trapped_base;
static s2l_u16 g_trapped_count;
static s2l_u16 g_conflict_port;
static s2l_u8  g_active_trap_mode;
static s2l_u8  g_ent_trapped;

/* Win3.1 static registration table (Remove_IO_Handler does not exist below 4.0). */
static s2l_u16 g_reg_ports[MAX_REG_PORTS];
static s2l_u8  g_reg_count;

/* Timers and IRQ8 state. */
static s2l_u32 g_switch_to;
static s2l_u32 g_dss_to;
static s2l_u32 g_rtc_irq;
static s2l_u8  g_rtc_saved_a;
static s2l_u8  g_rtc_saved_b;
static s2l_u8  g_rtc_active;
static s2l_u8  g_dss_active;
static s2l_u8  g_wave_using_dss;
static s2l_u8  g_wave_open;
static s2l_u8  g_inited;

/* A switch can overlap a 16 KiB bank M dump and its setup messages. */
static s2l_u8  g_midi_pending[32768];
static s2l_u16 g_midi_count;

static void ring0_outb(void *ctx, s2l_u16 port, s2l_u8 val) {
    (void)ctx;
    vxd_outb(port, val);
}

static s2l_u8 ring0_inb(void *ctx, s2l_u16 port) {
    (void)ctx;
    return (s2l_u8)vxd_inb(port);
}

static int is_win9x(void) {
    return (g_vmm_ver >= 0x0400u);
}

static int port_registered(s2l_u16 port) {
    s2l_u8 i;
    for (i = 0u; i < g_reg_count; i++) {
        if (g_reg_ports[i] == port) {
            return 1;
        }
    }
    return 0;
}

static void win31_register_range(s2l_u16 base, s2l_u16 count) {
    s2l_u16 i;
    for (i = 0u; i < count; i++) {
        s2l_u16 p = (s2l_u16)(base + i);
        if (port_registered(p) || g_reg_count >= MAX_REG_PORTS) {
            continue;
        }
        if (vxd_install_io_handler(p)) {
            vxd_disable_trapping(p);
            g_reg_ports[g_reg_count++] = p;
        } else if (g_conflict_port == 0u) {
            g_conflict_port = p;
        }
    }
}

static void win31_register_all_enabled(void) {
    s2l_u8 m;
    for (m = SND2LPT_DEV_OPL2; m < SND2LPT_DEV_COUNT; m++) {
        if (g_cfg.enabled_mask & (1u << m)) {
            win31_register_range(snd2lpt_mode_port(&g_cfg, m), snd2lpt_mode_port_count(m));
        }
    }
    if ((g_cfg.enabled_mask & (1u << SND2LPT_DEV_SID)) && (g_cfg.flags & SND2LPT_FLAG_SID_ENT)) {
        win31_register_range(SND2LPT_SID_ENT_PORT, 1u);
    }
}

static void clear_active_traps(void) {
    s2l_u16 i;
    if (is_win9x()) {
        for (i = 0u; i < g_trapped_count; i++) {
            vxd_remove_io_handler((s2l_u32)(g_trapped_base + i));
        }
        if (g_ent_trapped) {
            vxd_remove_io_handler(SND2LPT_SID_ENT_PORT);
        }
    } else {
        for (i = 0u; i < g_reg_count; i++) {
            vxd_disable_trapping(g_reg_ports[i]);
        }
    }
    g_trapped_base     = 0u;
    g_trapped_count    = 0u;
    g_ent_trapped      = 0u;
    g_active_trap_mode = SND2LPT_DEV_OFF;
}

/* Returns 0 on success, or conflicting port number on failure. */
static s2l_u16 apply_traps_for_mode(s2l_u8 mode) {
    s2l_u16 base;
    s2l_u16 count;
    s2l_u16 i;
    s2l_u16 j;
    s2l_u16 conflict = 0u;

    clear_active_traps();
    g_conflict_port = 0u;

    if (mode < SND2LPT_DEV_OPL2 || mode >= SND2LPT_DEV_COUNT) {
        return 0u;
    }
    base  = snd2lpt_mode_port(&g_cfg, mode);
    count = snd2lpt_mode_port_count(mode);
    if (base == 0u || count == 0u) {
        return 0u;
    }

    if (is_win9x()) {
        for (i = 0u; i < count; i++) {
            s2l_u16 p = (s2l_u16)(base + i);
            if (!vxd_install_io_handler(p)) {
                conflict = p;
                for (j = 0u; j < i; j++) {
                    vxd_remove_io_handler((s2l_u32)(base + j));
                }
                g_conflict_port = conflict;
                return conflict;
            }
        }
        if (mode == SND2LPT_DEV_SID && (g_cfg.flags & SND2LPT_FLAG_SID_ENT)) {
            if (vxd_install_io_handler(SND2LPT_SID_ENT_PORT)) {
                g_ent_trapped = 1u;
            } else {
                conflict = SND2LPT_SID_ENT_PORT;
                g_conflict_port = conflict;
            }
        }
    } else {
        for (i = 0u; i < count; i++) {
            s2l_u16 p = (s2l_u16)(base + i);
            if (port_registered(p)) {
                vxd_enable_trapping(p);
            } else if (conflict == 0u) {
                conflict = p;
            }
        }
        if (mode == SND2LPT_DEV_SID && (g_cfg.flags & SND2LPT_FLAG_SID_ENT)) {
            if (port_registered(SND2LPT_SID_ENT_PORT)) {
                vxd_enable_trapping(SND2LPT_SID_ENT_PORT);
                g_ent_trapped = 1u;
            } else if (conflict == 0u) {
                conflict = SND2LPT_SID_ENT_PORT;
            }
        }
        g_conflict_port = conflict;
    }

    g_trapped_base     = base;
    g_trapped_count    = count;
    g_active_trap_mode = mode;
    return conflict;
}

/* ---------------- Wave IRQ8 and DSS timer ---------------- */

static s2l_u8 cmos_read(s2l_u8 reg) {
    vxd_outb(0x70u, reg);
    return (s2l_u8)vxd_inb(0x71u);
}

static void cmos_write(s2l_u8 reg, s2l_u8 val) {
    vxd_outb(0x70u, reg);
    vxd_outb(0x71u, val);
}

static void wave_stop_hw(void) {
    s2l_u32 f;
    if (g_rtc_active) {
        f = vxd_pushf_cli();
        cmos_write(0x0Au, g_rtc_saved_a);
        cmos_write(0x0Bu, g_rtc_saved_b);
        (void)cmos_read(0x0Cu);
        vxd_popf(f);
        if (g_rtc_irq) {
            vxd_vpicd_mask(g_rtc_irq);
            vxd_vpicd_unhook(g_rtc_irq);
            g_rtc_irq = 0u;
        }
        g_rtc_active = 0u;
    }
    if (g_dss_active) {
        if (g_dss_to) {
            vxd_cancel_timeout(g_dss_to);
            g_dss_to = 0u;
        }
        vxd_vtd_end_min(1u);
        g_dss_active = 0u;
    }
    g_wave_using_dss = 0u;
}

static void wave_start_dss(void) {
    g_wave_using_dss = 1u;
    if (g_core.wave.out_rate != SND2LPT_DSS_RATE && g_core.wave.sample_rate != 0u) {
        snd2lpt_wave_set_out_rate(&g_core.wave, SND2LPT_DSS_RATE);
    }
    if (g_core.hw_mode != SND2LPT_DEV_DSS && g_core.switch_phase == 0u) {
        snd2lpt_switch_begin(&g_core, SND2LPT_DEV_DSS);
        if (!g_switch_to) {
            g_switch_to = vxd_set_timeout(SWITCH_DELAY_MS, 0u);
        }
    }
    if (!g_dss_active) {
        g_dss_active = 1u;
        vxd_vtd_begin_min(1u);
        g_dss_to = vxd_set_timeout(1u, 1u);
    }
}

static void wave_start_hw(void) {
    if (g_cfg.wave_dac_mode == SND2LPT_WAVE_DSS) {
        wave_start_dss();
        return;
    }
    if (!g_rtc_active) {
        g_rtc_irq = vxd_vpicd_virt_irq8();
        if (g_rtc_irq != 0u) {
            s2l_u32 f = vxd_pushf_cli();
            s2l_u8 rate_div = (g_cfg.wave_rtc_rate >= SND2LPT_RTC_16384) ? 0x02u : 0x03u;
            g_rtc_saved_a = cmos_read(0x0Au);
            g_rtc_saved_b = cmos_read(0x0Bu);
            cmos_write(0x0Au, (s2l_u8)((g_rtc_saved_a & 0xF0u) | rate_div));
            cmos_write(0x0Bu, (s2l_u8)(g_rtc_saved_b | 0x40u)); /* PIE = 1 */
            (void)cmos_read(0x0Cu);
            vxd_popf(f);
            vxd_vpicd_unmask(g_rtc_irq);
            g_rtc_active = 1u;
            g_wave_using_dss = 0u;
        } else {
            /* Fall back to DSS 7 kHz VTD timer when IRQ8 is unavailable. */
            wave_start_dss();
        }
    }
}

void vxd_rtc_tick(void) {
    if (!g_core.wave.playing || g_wave_using_dss) {
        return;
    }
    if (g_cfg.wave_dac_mode == SND2LPT_WAVE_COVOX) {
        snd2lpt_wave_tick_covox(&g_core);
    } else {
        snd2lpt_wave_tick_stereo(&g_core);
    }
}

void vxd_dss_timer(void) {
    g_dss_to = 0u;
    if (!g_dss_active) {
        return;
    }
    if (g_core.wave.playing && g_core.switch_phase == 0u) {
        snd2lpt_wave_tick_dss(&g_core);
    }
    g_dss_to = vxd_set_timeout(1u, 1u);
}

/* Intelligent MPU-401 playback belongs to the DOS VM that wrote the command.
 * A native Windows MIDI client sends its bytes directly through the driver API. */
static s2l_u32 mpu_vm, mpu_irq, mpu_to, mpu_last_ms;
static int mpu_asserted, mpu_timing;

static void mpu_signal(int high) {
    if (!mpu_irq || high == mpu_asserted) return;
    mpu_asserted = high;
    vxd_vpicd_request(mpu_irq, mpu_vm, high);
}

static void mpu_schedule(void) {
    mpu_signal((g_core.mpu_flags & MPU_IRQ) != 0);
    if (g_core.mpu_flags & MPU_TIMER) {
        if (mpu_to) return;
        if (!mpu_timing) {
            vxd_vtd_begin_min(1u);
            mpu_last_ms = vxd_time_ms();
            mpu_timing = 1;
        }
        mpu_to = vxd_set_timeout(1u, 2u);
        if (mpu_to) return;
    }
    if (mpu_timing) {
        if (mpu_to) vxd_cancel_timeout(mpu_to);
        mpu_to = 0u;
        vxd_vtd_end_min(1u);
        mpu_timing = 0;
    }
}

static void mpu_stop(void) {
    g_core.mpu_flags = 0;
    mpu_schedule();
    if (mpu_irq) vxd_vpicd_unhook(mpu_irq);
    mpu_irq = mpu_vm = 0;
}

void vxd_mpu_vm_exit(s2l_u32 vm) {
    if (vm && mpu_vm == vm) {
        mpu_stop();
        mpu401_io(&g_core.mpu, MPU_INIT, 0);
    }
}

void vxd_mpu_timer(void) {
    s2l_u32 now, elapsed;
    if (!mpu_timing) return;
    mpu_to = 0;
    now = vxd_time_ms();
    elapsed = now - mpu_last_ms;
    mpu_last_ms = now;
    /* Limit catch-up after Windows suspends a VM. */
    if (elapsed > 100u) elapsed = 100u;
    while (elapsed-- && (g_core.mpu_flags & MPU_TIMER)) {
        g_core.mpu_flags = mpu401_io(&g_core.mpu, MPU_TICK, 1000) & (MPU_TIMER | MPU_IRQ);
    }
    mpu_schedule();
}

static s2l_u8 mpu_port(s2l_u16 off, int out, s2l_u8 byte) {
    s2l_u8 result;
    if (g_core.switch_phase) return 0xFF;
    if (out && off == 1) {
        if (byte == 0xFF || byte == 0x3F) {
            mpu_stop();
        } else if (!g_core.mpu.uart) {
            s2l_u32 vm = vxd_dos_vm();
            if (vm != mpu_vm) {
                mpu_stop();
                mpu_vm = vm;
                /* Games that poll the ports also work when IRQ 9 is in use. */
                if (vm) mpu_irq = vxd_vpicd_virt_irq9();
            }
        }
    }
    if (!out && off == 0) mpu_signal(0);
    result = snd2lpt_io_midi(&g_core, off, out, byte);
    mpu_schedule();
    return result;
}

/* ---------------- Mode switching ---------------- */

static int midi_mode(s2l_u8 mode) {
    return mode == SND2LPT_DEV_MIDI || mode == SND2LPT_DEV_MT32 || mode == SND2LPT_DEV_CM32L;
}

void vxd_switch_timer(void) {
    g_switch_to = 0u;
    if (snd2lpt_switch_step(&g_core)) {
        g_switch_to = vxd_set_timeout(SWITCH_DELAY_MS, 0u);
    } else if (g_midi_count) {
        snd2lpt_midi_send_bytes(&g_core, g_midi_pending, g_midi_count);
        g_midi_count = 0u;
    }
}

static void start_mode_switch(s2l_u8 mode) {
    mpu_stop();
    if (g_core.switch_target != mode) {
        g_midi_count = 0u;
    }
    if (g_switch_to) {
        vxd_cancel_timeout(g_switch_to);
        g_switch_to = 0u;
    }
    g_cfg.active_mode = mode;
    if (mode == SND2LPT_DEV_OFF) {
        clear_active_traps();
        g_core.hw_mode = SND2LPT_DEV_OFF;
        g_core.switch_phase = 0u;
        return;
    }
    apply_traps_for_mode(mode);
    snd2lpt_switch_begin(&g_core, mode);
    g_switch_to = vxd_set_timeout(SWITCH_DELAY_MS, 0u);
}

static void load_ini_settings(void) {
    static const char sect[] = "SND2LPT";
    s2l_u16 flags = 0u;
    s2l_u32 mode;
    s2l_u32 rate;

    snd2lpt_config_defaults(&g_cfg);
    g_cfg.lpt_port     = (s2l_u16)vxd_get_profile_hex(sect, "LptPort", g_cfg.lpt_port);
    g_cfg.enabled_mask = (s2l_u16)(vxd_get_profile_hex(sect, "EnabledMask", g_cfg.enabled_mask) & SND2LPT_DEFAULT_MASK);
    g_cfg.port_opl2    = (s2l_u16)vxd_get_profile_hex(sect, "Opl2Port", g_cfg.port_opl2);
    g_cfg.port_tnd     = (s2l_u16)vxd_get_profile_hex(sect, "TndPort", g_cfg.port_tnd);
    g_cfg.port_cms     = (s2l_u16)vxd_get_profile_hex(sect, "CmsPort", g_cfg.port_cms);
    g_cfg.port_midi    = (s2l_u16)vxd_get_profile_hex(sect, "MidiPort", g_cfg.port_midi);
    g_cfg.port_sid     = (s2l_u16)vxd_get_profile_hex(sect, "SidPort", g_cfg.port_sid);
    g_cfg.port_ay      = (s2l_u16)vxd_get_profile_hex(sect, "AyPort", g_cfg.port_ay);

    mode = vxd_get_profile_dec(sect, "Mode", g_cfg.active_mode);
    g_cfg.active_mode = (mode < SND2LPT_DEV_COUNT) ? (s2l_u8)mode : SND2LPT_DEV_OFF;

    mode = vxd_get_profile_dec(sect, "WaveDac", g_cfg.wave_dac_mode);
    if (mode == SND2LPT_WAVE_COVOX || mode == SND2LPT_WAVE_STEREO || mode == SND2LPT_WAVE_DSS) {
        g_cfg.wave_dac_mode = (s2l_u8)mode;
    }

    rate = vxd_get_profile_dec(sect, "WaveRate", g_cfg.wave_rtc_rate);
    g_cfg.wave_rtc_rate = (rate >= SND2LPT_RTC_16384) ? SND2LPT_RTC_16384 : SND2LPT_RTC_8192;

    if (vxd_get_profile_bool(sect, "AutoMidi", 0u)) {
        flags |= SND2LPT_FLAG_AUTO_MIDI;
    }
    if (vxd_get_profile_bool(sect, "AutoWave", 0u)) {
        flags |= SND2LPT_FLAG_AUTO_WAVE;
    }
    if (vxd_get_profile_bool(sect, "SidEnt", 0u)) {
        flags |= SND2LPT_FLAG_SID_ENT;
    }
    g_cfg.flags = flags;
}

static void fill_status(snd2lpt_status_t *st) {
    s2l_memset(st, 0, sizeof(*st));
    st->version           = SND2LPT_PROTO_VER;
    st->vmm_version       = g_vmm_ver;
    st->active_mode       = g_cfg.active_mode;
    st->hw_mode           = g_core.hw_mode;
    st->switching         = (g_core.switch_phase != 0u) ? 1u : 0u;
    st->wave_active       = g_core.wave.playing;
    st->wave_using_dss    = g_wave_using_dss;
    st->trapped_base      = g_trapped_base;
    st->trapped_count     = g_trapped_count;
    st->conflict_port     = g_conflict_port;
    st->wave_bytes_played = g_core.wave.bytes_played;
    st->config            = g_cfg;
}

/* ---------------- Entry points called from vxd_entry.asm ---------------- */

void vxd_init(void) {
    snd2lpt_io_ops_t ops;
    if (g_inited) {
        return;
    }
    g_inited = 1u;

    ops.outb = ring0_outb;
    ops.inb  = ring0_inb;
    ops.ctx  = 0;

    g_vmm_ver = (s2l_u16)vxd_get_vmm_version();
    load_ini_settings();
    snd2lpt_core_init(&g_core, &ops, g_cfg.lpt_port);

    if (!is_win9x()) {
        win31_register_all_enabled();
    }
    if (g_cfg.active_mode != SND2LPT_DEV_OFF) {
        start_mode_switch(g_cfg.active_mode);
    }
}

void vxd_exit(void) {
    mpu_stop();
    g_midi_count = 0u;
    wave_stop_hw();
    if (g_switch_to) {
        vxd_cancel_timeout(g_switch_to);
        g_switch_to = 0u;
    }
    clear_active_traps();
    g_inited = 0u;
}

s2l_u32 vxd_io_dispatch(s2l_u32 port, s2l_u32 is_out, s2l_u32 val) {
    s2l_u16 p = (s2l_u16)port;
    if (g_ent_trapped && p == SND2LPT_SID_ENT_PORT) {
        return snd2lpt_io_sid_ent((int)is_out, (s2l_u8)val);
    }
    if (g_active_trap_mode >= SND2LPT_DEV_OPL2 && g_active_trap_mode < SND2LPT_DEV_COUNT) {
        if (p >= g_trapped_base && p < (s2l_u16)(g_trapped_base + g_trapped_count)) {
            if (midi_mode(g_active_trap_mode)) {
                return mpu_port((s2l_u16)(p - g_trapped_base), (int)is_out, (s2l_u8)val);
            }
            return snd2lpt_io_dispatch(&g_core, g_active_trap_mode,
                                       (s2l_u16)(p - g_trapped_base), (int)is_out, (s2l_u8)val);
        }
    }
    return 0xFFu;
}

s2l_u32 vxd_handle_api(s2l_u32 fn, const void *in_buf, s2l_u32 in_len,
                       void *out_buf, s2l_u32 out_len, s2l_u32 *bytes_ret) {
    if (bytes_ret) {
        *bytes_ret = 0u;
    }

    switch (fn) {
    case SND2LPT_FN_GET_STATUS:
        if (!out_buf || out_len < sizeof(snd2lpt_status_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        fill_status((snd2lpt_status_t *)out_buf);
        if (bytes_ret) {
            *bytes_ret = sizeof(snd2lpt_status_t);
        }
        return SND2LPT_OK;

    case SND2LPT_FN_SET_MODE: {
        s2l_u8 mode;
        if (!in_buf || in_len < 1u) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        mode = *(const s2l_u8 *)in_buf;
        if (mode != SND2LPT_DEV_OFF && mode >= SND2LPT_DEV_COUNT) {
            return SND2LPT_ERR_BAD_ARG;
        }
        if (mode != SND2LPT_DEV_OFF && !(g_cfg.enabled_mask & (1u << mode))) {
            return SND2LPT_ERR_DISABLED;
        }
        if (g_wave_open && mode != g_cfg.wave_dac_mode) {
            g_core.wave.playing = 0u;
            wave_stop_hw();
        }
        start_mode_switch(mode);
        if (out_buf && out_len >= sizeof(snd2lpt_status_t)) {
            fill_status((snd2lpt_status_t *)out_buf);
            if (bytes_ret) {
                *bytes_ret = sizeof(snd2lpt_status_t);
            }
        }
        return g_conflict_port ? SND2LPT_ERR_CONFLICT : SND2LPT_OK;
    }

    case SND2LPT_FN_SET_CONFIG: {
        const snd2lpt_config_t *nc;
        if (!in_buf || in_len < sizeof(snd2lpt_config_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        nc = (const snd2lpt_config_t *)in_buf;
        g_cfg = *nc;
        g_cfg.version = SND2LPT_PROTO_VER;
        g_cfg.size    = sizeof(snd2lpt_config_t);
        g_cfg.enabled_mask &= SND2LPT_DEFAULT_MASK;
        g_core.lpt_port = g_cfg.lpt_port;
        if (!is_win9x()) {
            win31_register_all_enabled();
        }
        if (g_cfg.active_mode != SND2LPT_DEV_OFF &&
            !(g_cfg.enabled_mask & (1u << g_cfg.active_mode))) {
            g_cfg.active_mode = SND2LPT_DEV_OFF;
        }
        start_mode_switch(g_cfg.active_mode);
        if (out_buf && out_len >= sizeof(snd2lpt_status_t)) {
            fill_status((snd2lpt_status_t *)out_buf);
            if (bytes_ret) {
                *bytes_ret = sizeof(snd2lpt_status_t);
            }
        }
        return g_conflict_port ? SND2LPT_ERR_CONFLICT : SND2LPT_OK;
    }

    case SND2LPT_FN_MIDI_WRITE:
        if (!in_buf || in_len == 0u || in_len > SND2LPT_MIDI_MAX_CHUNK) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        if (!midi_mode(g_cfg.active_mode)) {
            if ((g_cfg.flags & SND2LPT_FLAG_AUTO_MIDI) &&
                (g_cfg.enabled_mask & (1u << SND2LPT_DEV_MIDI))) {
                start_mode_switch(SND2LPT_DEV_MIDI);
            } else {
                return SND2LPT_OK;
            }
        }
        if (g_core.switch_phase != 0u) {
            if (in_len > sizeof(g_midi_pending) - g_midi_count) {
                return SND2LPT_ERR_BUSY;
            }
            s2l_memcpy(g_midi_pending + g_midi_count, in_buf, in_len);
            g_midi_count += (s2l_u16)in_len;
            return SND2LPT_OK;
        }
        snd2lpt_midi_send_bytes(&g_core, (const s2l_u8 *)in_buf, (s2l_u16)in_len);
        return SND2LPT_OK;

    case SND2LPT_FN_MIDI_RESET:
        g_midi_count = 0u;
        if (midi_mode(g_cfg.active_mode) && g_core.switch_phase == 0u) {
            mpu_stop();
            snd2lpt_midi_reset(&g_core);
        }
        return SND2LPT_OK;

    case SND2LPT_FN_WAVE_OPEN: {
        const snd2lpt_wave_open_t *wo;
        s2l_u32 out_rate;
        if (!in_buf || in_len < sizeof(snd2lpt_wave_open_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        wo = (const snd2lpt_wave_open_t *)in_buf;
        if (g_cfg.flags & SND2LPT_FLAG_AUTO_WAVE) {
            if (g_cfg.active_mode != g_cfg.wave_dac_mode &&
                (g_cfg.enabled_mask & (1u << g_cfg.wave_dac_mode))) {
                start_mode_switch(g_cfg.wave_dac_mode);
            }
        }
        out_rate = (g_cfg.wave_dac_mode == SND2LPT_WAVE_DSS)
                   ? SND2LPT_DSS_RATE : g_cfg.wave_rtc_rate;
        snd2lpt_wave_open(&g_core.wave, wo->sample_rate, wo->channels,
                          wo->bits_per_sample, out_rate);
        g_wave_open = 1u;
        return SND2LPT_OK;
    }

    case SND2LPT_FN_WAVE_WRITE: {
        const snd2lpt_wave_write_t *ww;
        s2l_u32 wrote;
        if (!in_buf || in_len < 4u) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        ww = (const snd2lpt_wave_write_t *)in_buf;
        if (ww->length > SND2LPT_WAVE_MAX_CHUNK || (s2l_u32)ww->length + 4u > in_len) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        wrote = snd2lpt_wave_write(&g_core.wave, ww->data, ww->length);
        if (out_buf && out_len >= 4u) {
            *(s2l_u32 *)out_buf = wrote;
            if (bytes_ret) {
                *bytes_ret = 4u;
            }
        }
        return SND2LPT_OK;
    }

    case SND2LPT_FN_WAVE_CTRL: {
        s2l_u8 cmd;
        if (!in_buf || in_len < 1u) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        cmd = *(const s2l_u8 *)in_buf;
        switch (cmd) {
        case SND2LPT_WCMD_START:
        case SND2LPT_WCMD_RESTART:
            g_core.wave.playing = 1u;
            if (g_cfg.active_mode == SND2LPT_DEV_COVOX ||
                g_cfg.active_mode == SND2LPT_DEV_STEREO ||
                g_cfg.active_mode == SND2LPT_DEV_DSS) {
                wave_start_hw();
            }
            break;
        case SND2LPT_WCMD_PAUSE:
            g_core.wave.playing = 0u;
            break;
        case SND2LPT_WCMD_RESET:
            snd2lpt_wave_reset(&g_core.wave);
            wave_stop_hw();
            break;
        case SND2LPT_WCMD_CLOSE:
            snd2lpt_wave_reset(&g_core.wave);
            wave_stop_hw();
            g_wave_open = 0u;
            break;
        default:
            return SND2LPT_ERR_BAD_ARG;
        }
        if (out_buf && out_len >= 4u) {
            *(s2l_u32 *)out_buf = g_core.wave.bytes_played;
            if (bytes_ret) {
                *bytes_ret = 4u;
            }
        }
        return SND2LPT_OK;
    }

    case SND2LPT_FN_WAVE_GETPOS:
        if (!out_buf || out_len < sizeof(snd2lpt_wave_pos_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        ((snd2lpt_wave_pos_t *)out_buf)->bytes_played  = g_core.wave.bytes_played;
        ((snd2lpt_wave_pos_t *)out_buf)->ring_buffered = snd2lpt_wave_buffered(&g_core.wave);
        if (bytes_ret) {
            *bytes_ret = sizeof(snd2lpt_wave_pos_t);
        }
        return SND2LPT_OK;

    default:
        return SND2LPT_ERR_BAD_FN;
    }
}

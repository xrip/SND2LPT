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
extern void   *vxd_heap_alloc(s2l_u32 size);
extern void    vxd_heap_free(void *ptr);

#define probe_in vxd_inb
#define probe_out vxd_outb
#include "../../common/lpt_probe.h"

#define voxf_in vxd_inb
#define voxf_out vxd_outb
#define voxf_ticks() ((uint16_t)vxd_time_ms())
#define VOXF_HZ 1000u
#include "../../common/voxf_wire.h"

#define MAX_REG_PORTS 72u /* Non-overlapping chip ranges, including SID ENT. */
#define SWITCH_DELAY_MS 60u
#define MIDI_PENDING_SIZE 32768u

typedef s2l_u8 (*io_handler_fn)(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);

static snd2lpt_core_t   g_core;
static snd2lpt_config_t g_cfg;
static s2l_u16 g_supported;
static snd2lpt_pins_t g_pins;
static s2l_u16 g_vmm_ver;
static s2l_u16 g_trapped_base;
static s2l_u16 g_trapped_count;
static s2l_u16 g_conflict_port;
static s2l_u8  g_ent_trapped;
static io_handler_fn g_active_io_fn;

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
static s2l_u8  g_wave_open;
static s2l_u8  g_inited;
static s2l_u8  g_flashing;
static s2l_u32 g_flash_ms;

/* Allocated only while a mode switch overlaps a SysEx bank M dump. */
static s2l_u8 *g_midi_pending;
static s2l_u16 g_midi_count;

static s2l_u8 mpu_port(snd2lpt_core_t *c, s2l_u16 off, int out, s2l_u8 byte);

static io_handler_fn handler_for_mode(s2l_u8 mode) {
    switch (mode) {
    case SND2LPT_DEV_OPL2:
    case SND2LPT_DEV_OPL3:  return snd2lpt_io_opl2;
    case SND2LPT_DEV_TND:   return snd2lpt_io_tnd;
    case SND2LPT_DEV_CMS:   return snd2lpt_io_cms;
    case SND2LPT_DEV_MT32:
    case SND2LPT_DEV_CM32L:
    case SND2LPT_DEV_MIDI:  return mpu_port;
    case SND2LPT_DEV_SID:   return snd2lpt_io_sid;
    case SND2LPT_DEV_AY:    return snd2lpt_io_ay;
    default:                return 0;
    }
}

static void free_midi_pending(void) {
    if (g_midi_pending && !g_core.switch_phase && !g_midi_count) {
        void *p = g_midi_pending;
        g_midi_pending = 0;
        vxd_heap_free(p);
    }
}

static void free_wave_ring(void) {
    if (g_core.wave.ring) {
        void *p = g_core.wave.ring;
        g_core.wave.ring = 0;
        vxd_heap_free(p);
    }
}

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

static s2l_u16 enabled_modes(void) {
    return g_supported & g_cfg.enabled_mask;
}

static int enabled(s2l_u8 mode) {
    return mode < SND2LPT_DEV_COUNT && (enabled_modes() & (1u << mode));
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
        if (enabled(m)) {
            win31_register_range(snd2lpt_mode_port(&g_cfg, m), snd2lpt_mode_port_count(m));
        }
    }
    if (enabled(SND2LPT_DEV_SID) && (g_cfg.flags & SND2LPT_FLAG_SID_ENT)) {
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
    g_trapped_base  = 0u;
    g_trapped_count = 0u;
    g_ent_trapped   = 0u;
    g_active_io_fn  = 0;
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

    g_trapped_base  = base;
    g_trapped_count = count;
    g_active_io_fn  = handler_for_mode(mode);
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
}

static void wave_start_dss(void) {
    if (g_core.hw_mode != SND2LPT_DEV_DSS && g_core.switch_phase == 0u) {
        snd2lpt_wave_set_out_rate(&g_core.wave, SND2LPT_DSS_RATE);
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
    /* A pause releases the timer but leaves the board in DSS mode. */
    if (g_core.switch_target == SND2LPT_DEV_DSS) {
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
        } else if (enabled(SND2LPT_DEV_DSS)) {
            /* Fall back to DSS 7 kHz VTD timer when IRQ8 is unavailable. */
            wave_start_dss();
        }
    }
}

void vxd_rtc_tick(void) {
    if (!g_core.wave.playing || g_dss_active || g_core.switch_phase) {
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
        s2l_u32 f;
        mpu_stop();
        f = vxd_pushf_cli();
        mpu401_io(&g_core.mpu, MPU_INIT, 0);
        vxd_popf(f);
    }
}

void vxd_mpu_timer(void) {
    s2l_u32 now, elapsed, f;
    if (!mpu_timing) return;
    mpu_to = 0;
    now = vxd_time_ms();
    elapsed = now - mpu_last_ms;
    mpu_last_ms = now;
    /* Limit catch-up after Windows suspends a VM. */
    if (elapsed > 100u) elapsed = 100u;
    f = vxd_pushf_cli();
    while (elapsed-- && (g_core.mpu_flags & MPU_TIMER)) {
        g_core.mpu_flags = mpu401_io(&g_core.mpu, MPU_TICK, 1000) & (MPU_TIMER | MPU_IRQ);
    }
    vxd_popf(f);
    mpu_schedule();
}

static s2l_u8 mpu_port(snd2lpt_core_t *c, s2l_u16 off, int out, s2l_u8 byte) {
    s2l_u8 result;
    s2l_u32 f;
    if (c->switch_phase || g_midi_count) return 0xFF;
    if (c->mpu.uart) {
        if (!out && off == 1 && !c->mpu.count) return 0x80;
        if (out && off == 0) {
            f = vxd_pushf_cli();
            snd2lpt_midi_send_raw_byte(c, byte, 0);
            vxd_popf(f);
            return 0xFF;
        }
    }
    if (out && off == 1) {
        if (byte == 0x3F) {
            mpu_stop();
        } else if (byte == 0xFF || !c->mpu.uart) {
            s2l_u32 vm = vxd_dos_vm();
            if (byte == 0xFF || vm != mpu_vm) {
                mpu_stop();
                mpu_vm = vm;
                /* Games can poll the ports when IRQ 9 is busy. */
                if (vm) mpu_irq = vxd_vpicd_virt_irq9();
            }
        }
    }
    if (!out && off == 0) mpu_signal(0);
    f = vxd_pushf_cli();
    result = snd2lpt_io_midi(c, off, out, byte);
    vxd_popf(f);
    mpu_schedule();
    return result;
}

/* ---------------- Mode switching ---------------- */

static int midi_mode(s2l_u8 mode) {
    return mode == SND2LPT_DEV_MIDI || mode == SND2LPT_DEV_MT32 || mode == SND2LPT_DEV_CM32L;
}

static s2l_u8 auto_midi_mode(void) {
    if (enabled(SND2LPT_DEV_MIDI))  return SND2LPT_DEV_MIDI;
    if (enabled(SND2LPT_DEV_CM32L)) return SND2LPT_DEV_CM32L;
    if (enabled(SND2LPT_DEV_MT32))  return SND2LPT_DEV_MT32;
    return SND2LPT_DEV_OFF;
}

static void pin_timer(void);

void vxd_switch_timer(void) {
    s2l_u16 pos = 0u;
    s2l_u32 f = vxd_pushf_cli();
    g_switch_to = 0u;
    if (g_pins.phase) {
        vxd_popf(f);
        pin_timer();
        return;
    }
    if (snd2lpt_switch_step(&g_core)) {
        vxd_popf(f);
        g_switch_to = vxd_set_timeout(SWITCH_DELAY_MS, 0u);
        return;
    }

    /* IRQ8 can fail while the board switches to the requested DAC. */
    if (g_dss_active && g_core.hw_mode != SND2LPT_DEV_DSS) {
        vxd_popf(f);
        wave_start_dss();
        return;
    }

    /* A new switch can take the queue between chunks. */
    while (!g_core.switch_phase && g_midi_pending && pos < g_midi_count) {
        s2l_u16 chunk = (s2l_u16)(g_midi_count - pos);
        if (chunk > SND2LPT_MIDI_MAX_CHUNK) chunk = SND2LPT_MIDI_MAX_CHUNK;
        snd2lpt_midi_send_bytes(&g_core, g_midi_pending + pos, chunk);
        pos += chunk;
        if (pos == g_midi_count) {
            g_midi_count = 0u;
            break;
        }
        vxd_popf(f);
        f = vxd_pushf_cli();
    }
    vxd_popf(f);
    free_midi_pending();
}

static void start_mode_switch(s2l_u8 mode) {
    s2l_u32 f;
    mpu_stop();
    f = vxd_pushf_cli();
    if (g_core.switch_target != mode) {
        g_midi_count = 0u;
    }
    vxd_popf(f);
    if (g_switch_to) {
        vxd_cancel_timeout(g_switch_to);
        g_switch_to = 0u;
    }
    g_cfg.active_mode = mode;
    if (mode == SND2LPT_DEV_OFF) {
        clear_active_traps();
        g_conflict_port = 0u;
        f = vxd_pushf_cli();
        g_core.hw_mode = SND2LPT_DEV_OFF;
        g_core.switch_phase = 0u;
        vxd_popf(f);
        free_midi_pending();
        return;
    }
    apply_traps_for_mode(mode);
    f = vxd_pushf_cli();
    snd2lpt_switch_begin(&g_core, mode);
    vxd_popf(f);
    g_switch_to = vxd_set_timeout(SWITCH_DELAY_MS, 0u);
}

/* A manual change may stop playback. An automatic change must wait. */
static void stop_for_probe(void) {
    if (g_wave_open) {
        g_core.wave.playing = 0u;
        wave_stop_hw();
    }
    if (mpu_timing) mpu_stop();
}

static void detect_modes(void) {
    /* A probe owns the data latch. Never interleave it with live playback. */
    if (g_pins.phase || g_core.switch_phase || g_midi_count || g_core.wave.playing || mpu_timing) return;
    g_supported = (s2l_u16)probe_modes(g_cfg.lpt_port);
    if (!is_win9x()) win31_register_all_enabled();
    if (g_cfg.active_mode != SND2LPT_DEV_OFF && !enabled(g_cfg.active_mode)) {
        start_mode_switch(SND2LPT_DEV_OFF);
    } else if (g_cfg.active_mode != SND2LPT_DEV_OFF) {
        snd2lpt_park_ctrl(&g_core, g_cfg.active_mode);
    }
}

static void pin_timer(void) {
    s2l_u16 delay = snd2lpt_pin_step(&g_core, &g_pins);
    if (delay) {
        g_switch_to = vxd_set_timeout(delay, 0u);
        if (g_switch_to) return;
        vxd_outb(g_cfg.lpt_port + 2u, SND2LPT_CTRL_CLEAR);
        g_pins.phase = g_pins.paths = 0;
        g_supported = 0;
        start_mode_switch(SND2LPT_DEV_OFF);
        return;
    }
    detect_modes();
    if (enabled(g_cfg.active_mode)) start_mode_switch(g_cfg.active_mode);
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

static void fill_status(snd2lpt_status_t *st, s2l_u32 *bytes_ret) {
    s2l_memset(st, 0, sizeof(*st));
    st->version           = SND2LPT_PROTO_VER;
    st->supported_mask    = g_supported;
    st->vmm_version       = g_vmm_ver;
    st->active_mode       = g_cfg.active_mode;
    st->hw_mode           = g_core.hw_mode;
    st->switching         = g_core.switch_phase || g_flashing;
    st->wave_active       = g_core.wave.playing;
    st->wave_using_dss    = g_dss_active;
    st->trapped_base      = g_trapped_base;
    st->trapped_count     = g_trapped_count;
    st->conflict_port     = g_conflict_port;
    st->wave_bytes_played = g_core.wave.bytes_played;
    st->config            = g_cfg;
    if (bytes_ret) *bytes_ret = sizeof(*st);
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

    detect_modes();
    if (g_cfg.active_mode != SND2LPT_DEV_OFF) {
        start_mode_switch(g_cfg.active_mode);
    }
}

void vxd_exit(void) {
    g_flashing = 0u;
    mpu_stop();
    g_supported = 0u;
    if (g_pins.phase) {
        vxd_outb(g_cfg.lpt_port + 2u, SND2LPT_CTRL_CLEAR);
        g_pins.phase = 0;
    }
    g_midi_count = 0u;
    if (g_midi_pending) {
        vxd_heap_free(g_midi_pending);
        g_midi_pending = 0;
    }
    wave_stop_hw();
    free_wave_ring();
    g_wave_open = 0u;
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
    if (g_active_io_fn && (s2l_u16)(p - g_trapped_base) < g_trapped_count) {
        return g_active_io_fn(&g_core, (s2l_u16)(p - g_trapped_base), (int)is_out, (s2l_u8)val);
    }
    return 0xFFu;
}

s2l_u32 vxd_handle_api(s2l_u32 fn, const void *in_buf, s2l_u32 in_len,
                       void *out_buf, s2l_u32 out_len, s2l_u32 *bytes_ret) {
    if (bytes_ret) {
        *bytes_ret = 0u;
    }

    /* Release the port if the tray program stopped between pages. */
    if (g_flashing && vxd_time_ms() - g_flash_ms > 15000u) g_flashing = 0u;
    if (g_flashing && fn != SND2LPT_FN_FLASH && fn != SND2LPT_FN_GET_STATUS) {
        return SND2LPT_ERR_BUSY;
    }
    if (g_pins.phase && fn != SND2LPT_FN_GET_STATUS && fn != SND2LPT_FN_PINS) {
        return SND2LPT_ERR_BUSY;
    }
    switch (fn) {
    case SND2LPT_FN_FLASH: {
        VoxPacket p;
        VoxReply reply = {{0, 0, 0, 0}};
        if (!in_buf || in_len != sizeof(p) || !out_buf || out_len < sizeof(reply))
            return SND2LPT_ERR_BAD_SIZE;
        s2l_memcpy(&p, in_buf, sizeof(p));
        if (p.command == VOXF_ENTER) {
            if (g_flashing || g_core.switch_phase || g_wave_open || mpu_timing || g_midi_count)
                return SND2LPT_ERR_BUSY;
            start_mode_switch(SND2LPT_DEV_OFF);
            g_supported = 0;
            g_flashing = 1;
        } else if (!g_flashing) {
            return SND2LPT_ERR_BAD_ARG;
        }
        g_flash_ms = vxd_time_ms();
        if (p.command == VOXF_END) g_flashing = 0;
        if (!voxf_wire(g_cfg.lpt_port, &p, &reply)) return SND2LPT_ERR_BAD_ARG;
        s2l_memcpy(out_buf, &reply, sizeof(reply));
        if (bytes_ret) *bytes_ret = sizeof(reply);
        return SND2LPT_OK;
    }
    case SND2LPT_FN_PINS:
        if (!out_buf || out_len < sizeof(g_pins)) return SND2LPT_ERR_BAD_SIZE;
        if (in_len) {
            if (!in_buf || in_len != 1 || *(const s2l_u8 *)in_buf != 1u) return SND2LPT_ERR_BAD_ARG;
            if (g_pins.phase || g_core.switch_phase || g_wave_open || mpu_timing || g_midi_count) {
                return SND2LPT_ERR_BUSY;
            }
            mpu_stop();
            clear_active_traps();
            s2l_memset(&g_pins, 0, sizeof(g_pins));
            pin_timer();
        }
        s2l_memcpy(out_buf, &g_pins, sizeof(g_pins));
        if (bytes_ret) *bytes_ret = sizeof(g_pins);
        return SND2LPT_OK;

    case SND2LPT_FN_GET_STATUS:
        if (!out_buf || out_len < sizeof(snd2lpt_status_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        if (!g_flashing) detect_modes();
        fill_status((snd2lpt_status_t *)out_buf, bytes_ret);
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
        if (mode != SND2LPT_DEV_OFF && (g_core.wave.playing || mpu_timing) && !enabled(mode)) {
            return SND2LPT_ERR_DISABLED;
        }
        stop_for_probe();
        if (mode != SND2LPT_DEV_OFF) {
            detect_modes();
            if (!enabled(mode)) return SND2LPT_ERR_DISABLED;
        }
        start_mode_switch(mode);
        if (out_buf && out_len >= sizeof(snd2lpt_status_t)) {
            fill_status((snd2lpt_status_t *)out_buf, bytes_ret);
        }
        return g_conflict_port ? SND2LPT_ERR_CONFLICT : SND2LPT_OK;
    }

    case SND2LPT_FN_SET_CONFIG: {
        const snd2lpt_config_t *nc;
        if (!in_buf || in_len < sizeof(snd2lpt_config_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        nc = (const snd2lpt_config_t *)in_buf;
        stop_for_probe();
        if (nc->lpt_port != g_cfg.lpt_port) {
            start_mode_switch(SND2LPT_DEV_OFF);
            g_supported = 0u;
        }
        g_cfg = *nc;
        g_cfg.version = SND2LPT_PROTO_VER;
        g_cfg.size    = sizeof(snd2lpt_config_t);
        g_cfg.enabled_mask &= SND2LPT_DEFAULT_MASK;
        g_core.lpt_port = g_cfg.lpt_port;
        detect_modes();
        if (!enabled(g_cfg.active_mode)) {
            g_cfg.active_mode = SND2LPT_DEV_OFF;
        }
        start_mode_switch(g_cfg.active_mode);
        if (out_buf && out_len >= sizeof(snd2lpt_status_t)) {
            fill_status((snd2lpt_status_t *)out_buf, bytes_ret);
        }
        return g_conflict_port ? SND2LPT_ERR_CONFLICT : SND2LPT_OK;
    }

    case SND2LPT_FN_MIDI_WRITE: {
        s2l_u32 f;
        if (!in_buf || in_len == 0u || in_len > SND2LPT_MIDI_MAX_CHUNK) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        if (!midi_mode(g_cfg.active_mode)) {
            s2l_u8 target;
            if (!(g_cfg.flags & SND2LPT_FLAG_AUTO_MIDI)) return SND2LPT_ERR_DISABLED;
            if (g_core.wave.playing) return SND2LPT_ERR_BUSY;
            detect_modes();
            target = auto_midi_mode();
            if (target == SND2LPT_DEV_OFF) return SND2LPT_ERR_DISABLED;
            start_mode_switch(target);
        }
        if ((g_core.switch_phase || g_midi_count) && !g_midi_pending) {
            g_midi_pending = (s2l_u8 *)vxd_heap_alloc(MIDI_PENDING_SIZE);
        }
        f = vxd_pushf_cli();
        if (g_core.switch_phase || g_midi_count) {
            if (!g_midi_pending || in_len > MIDI_PENDING_SIZE - g_midi_count) {
                vxd_popf(f);
                return SND2LPT_ERR_BUSY;
            }
            s2l_memcpy(g_midi_pending + g_midi_count, in_buf, in_len);
            g_midi_count += (s2l_u16)in_len;
        } else {
            snd2lpt_midi_send_bytes(&g_core, (const s2l_u8 *)in_buf, (s2l_u16)in_len);
        }
        vxd_popf(f);
        free_midi_pending();
        return SND2LPT_OK;
    }

    case SND2LPT_FN_MIDI_RESET: {
        s2l_u32 f = vxd_pushf_cli();
        g_midi_count = 0u;
        if (midi_mode(g_cfg.active_mode) && g_core.switch_phase == 0u) {
            vxd_popf(f);
            mpu_stop();
            f = vxd_pushf_cli();
            snd2lpt_midi_reset(&g_core);
        }
        vxd_popf(f);
        free_midi_pending();
        return SND2LPT_OK;
    }

    case SND2LPT_FN_WAVE_OPEN: {
        const snd2lpt_wave_open_t *wo;
        s2l_u32 out_rate;
        if (!in_buf || in_len < sizeof(snd2lpt_wave_open_t)) {
            return SND2LPT_ERR_BAD_SIZE;
        }
        wo = (const snd2lpt_wave_open_t *)in_buf;
        if (mpu_timing) return SND2LPT_ERR_BUSY;
        if (g_cfg.active_mode != g_cfg.wave_dac_mode) detect_modes();
        if (!enabled(g_cfg.wave_dac_mode) || !(SND2LPT_WAVE_MASK & (1u << g_cfg.wave_dac_mode))) {
            return SND2LPT_ERR_DISABLED;
        }
        if (g_cfg.active_mode != g_cfg.wave_dac_mode && !(g_cfg.flags & SND2LPT_FLAG_AUTO_WAVE)) {
            return SND2LPT_ERR_DISABLED;
        }
        if (!g_core.wave.ring) {
            g_core.wave.ring = (s2l_u8 *)vxd_heap_alloc(SND2LPT_WAVE_RING_SIZE);
            if (!g_core.wave.ring) return SND2LPT_ERR_BUSY;
        }
        if (g_cfg.active_mode != g_cfg.wave_dac_mode || g_core.switch_target != g_cfg.wave_dac_mode) {
            start_mode_switch(g_cfg.wave_dac_mode);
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
        if (!g_wave_open || !enabled(g_cfg.wave_dac_mode)) return SND2LPT_ERR_DISABLED;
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
            if (!g_wave_open || !enabled(g_cfg.wave_dac_mode)) return SND2LPT_ERR_DISABLED;
            if (g_cfg.active_mode != g_cfg.wave_dac_mode) return SND2LPT_ERR_DISABLED;
            g_core.wave.playing = 1u;
            wave_start_hw();
            if (!g_rtc_active && !g_dss_active) {
                g_core.wave.playing = 0u;
                return SND2LPT_ERR_BUSY;
            }
            break;
        case SND2LPT_WCMD_PAUSE:
            g_core.wave.playing = 0u;
            wave_stop_hw();
            break;
        case SND2LPT_WCMD_RESET:
            snd2lpt_wave_reset(&g_core.wave);
            wave_stop_hw();
            break;
        case SND2LPT_WCMD_CLOSE:
            snd2lpt_wave_reset(&g_core.wave);
            wave_stop_hw();
            free_wave_ring();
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

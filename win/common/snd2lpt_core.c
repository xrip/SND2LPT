/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <stddef.h>
#include "snd2lpt_core.h"

#if defined(__WATCOMC__) && defined(__386__)
static void fast_memset32(void *dst, s2l_u32 val, s2l_u32 len);
#pragma aux fast_memset32 = \
    "cld" \
    "mov ah, al" \
    "mov dx, ax" \
    "shl eax, 16" \
    "mov ax, dx" \
    "mov edx, ecx" \
    "shr ecx, 2" \
    "rep stosd" \
    "mov ecx, edx" \
    "and ecx, 3" \
    "rep stosb" \
    parm [edi] [eax] [ecx] \
    modify exact [eax ecx edx edi]

static void fast_memcpy32(void *dst, const void *src, s2l_u32 len);
#pragma aux fast_memcpy32 = \
    "cld" \
    "mov eax, ecx" \
    "shr ecx, 2" \
    "rep movsd" \
    "mov ecx, eax" \
    "and ecx, 3" \
    "rep movsb" \
    parm [edi] [esi] [ecx] \
    modify exact [eax ecx esi edi]
#endif

void s2l_memset(void *dst, s2l_u8 val, s2l_u32 len) {
#if defined(__WATCOMC__) && defined(__386__)
    if (len) fast_memset32(dst, val, len);
#else
    s2l_u8 *p = (s2l_u8 *)dst;
    while (len--) {
        *p++ = val;
    }
#endif
}

void s2l_memcpy(void *dst, const void *src, s2l_u32 len) {
#if defined(__WATCOMC__) && defined(__386__)
    if (len) fast_memcpy32(dst, src, len);
#elif defined(__WATCOMC__)
    s2l_u8 *d = (s2l_u8 *)dst;
    const s2l_u8 *s = (const s2l_u8 *)src;
    while (len >= 2u) {
        *(s2l_u16 *)d = *(const s2l_u16 *)s;
        d += 2u;
        s += 2u;
        len -= 2u;
    }
    if (len) {
        *d = *s;
    }
#else
    s2l_u8 *d = (s2l_u8 *)dst;
    const s2l_u8 *s = (const s2l_u8 *)src;
    while (len--) {
        *d++ = *s++;
    }
#endif
}

void snd2lpt_config_defaults(snd2lpt_config_t *cfg) {
    s2l_memset(cfg, 0, sizeof(*cfg));
    cfg->version       = SND2LPT_PROTO_VER;
    cfg->size          = sizeof(*cfg);
    cfg->lpt_port      = SND2LPT_DEFAULT_LPT;
    cfg->active_mode   = SND2LPT_DEV_MIDI;
    cfg->wave_dac_mode = SND2LPT_WAVE_STEREO;
    cfg->enabled_mask  = SND2LPT_DEFAULT_MASK;
    cfg->port_opl2     = SND2LPT_DEFAULT_OPL2;
    cfg->port_tnd      = SND2LPT_DEFAULT_TND;
    cfg->port_cms      = SND2LPT_DEFAULT_CMS;
    cfg->port_midi     = SND2LPT_DEFAULT_MIDI;
    cfg->port_sid      = SND2LPT_DEFAULT_SID;
    cfg->port_ay       = SND2LPT_DEFAULT_AY;
    cfg->wave_rtc_rate = SND2LPT_RTC_8192;
    cfg->flags         = 0u;
}

s2l_u16 snd2lpt_mode_port(const snd2lpt_config_t *cfg, s2l_u8 mode) {
    switch (mode) {
    case SND2LPT_DEV_OPL2:
    case SND2LPT_DEV_OPL3: return cfg->port_opl2;
    case SND2LPT_DEV_TND:  return cfg->port_tnd;
    case SND2LPT_DEV_CMS:  return cfg->port_cms;
    case SND2LPT_DEV_MT32:
    case SND2LPT_DEV_CM32L:
    case SND2LPT_DEV_MIDI: return cfg->port_midi;
    case SND2LPT_DEV_SID:  return cfg->port_sid;
    case SND2LPT_DEV_AY:   return cfg->port_ay;
    default:               return 0u;
    }
}

s2l_u16 snd2lpt_mode_port_count(s2l_u8 mode) {
    switch (mode) {
    case SND2LPT_DEV_OPL2: return SND2LPT_PORTS_OPL2;
    case SND2LPT_DEV_OPL3: return SND2LPT_PORTS_OPL3;
    case SND2LPT_DEV_TND:  return SND2LPT_PORTS_TND;
    case SND2LPT_DEV_CMS:  return SND2LPT_PORTS_CMS;
    case SND2LPT_DEV_MT32:
    case SND2LPT_DEV_CM32L:
    case SND2LPT_DEV_MIDI: return SND2LPT_PORTS_MIDI;
    case SND2LPT_DEV_SID:  return SND2LPT_PORTS_SID;
    case SND2LPT_DEV_AY:   return SND2LPT_PORTS_AY;
    default:               return 0u;
    }
}

s2l_u8 snd2lpt_midi_short_len(s2l_u8 status) {
    if (status < 0x80u) {
        return 0u;
    }
    if (status < 0xC0u) {
        return 3u;
    }
    if (status < 0xE0u) {
        return 2u;
    }
    if (status < 0xF0u) {
        return 3u;
    }
    switch (status) {
    case 0xF1u:
    case 0xF3u:
        return 2u;
    case 0xF2u:
        return 3u;
    default:
        return 1u;
    }
}

#ifndef SND2LPT_USER_ONLY

#if defined(SND2LPT_VXD_RING0) && defined(__WATCOMC__) && defined(__386__)
static void raw_outb(s2l_u16 port, s2l_u8 val);
#pragma aux raw_outb = "out dx, al" parm [dx] [al] modify exact []
static s2l_u8 raw_inb(s2l_u16 port);
#pragma aux raw_inb = "in al, dx" parm [dx] value [al] modify exact [al]
#define CORE_OUTB(c, port, val) raw_outb((port), (val))
#define CORE_INB(c, port)       raw_inb((port))
#else
#define CORE_OUTB(c, port, val) (c)->io.outb((c)->io.ctx, (port), (val))
#define CORE_INB(c, port)       (c)->io.inb((c)->io.ctx, (port))
#endif

void snd2lpt_core_reset_chips(snd2lpt_core_t *c) {
    c->opl_addr     = 0u;
    c->opl_status   = 0u;
    c->cms_detect   = 0u;
    mpu401_io(&c->mpu, MPU_INIT, 0);
    c->mpu_flags    = 0u;
    c->sid_last_bus = 0u;
    c->sid_v3_flo   = 0u;
    c->sid_v3_fhi   = 0u;
    c->sid_v3_ctrl  = 0u;
    c->sid_osc3     = 0x37u;
    c->ay_index     = 0u;
    c->ay_mode      = 0u;
    s2l_memset(c->ay_regs, 0, sizeof(c->ay_regs));
}

void snd2lpt_core_init(snd2lpt_core_t *c, const snd2lpt_io_ops_t *io, s2l_u16 lpt_port) {
    s2l_memset(c, 0, sizeof(*c));
    if (io) {
        c->io = *io;
    }
    c->lpt_port = lpt_port;
    c->hw_mode  = SND2LPT_DEV_OFF;
    snd2lpt_core_reset_chips(c);
}

/* Even-parity PCVX mode-switch code: bits 7:6 = 11, bits 5:1 = (id + 2), bit 0 = parity. */
s2l_u8 snd2lpt_pcvx_byte(s2l_u8 dev_id) {
    s2l_u8 b = (s2l_u8)(0xC0u | (((dev_id + 2u) & 0x1Fu) << 1));
    s2l_u8 p = b;
    p ^= (s2l_u8)(p >> 4);
    p ^= (s2l_u8)(p >> 2);
    p ^= (s2l_u8)(p >> 1);
    if (p & 1u) {
        b |= 1u;
    }
    return b;
}

void snd2lpt_park_ctrl(snd2lpt_core_t *c, s2l_u8 dev_id) {
    /* Falling-edge modes idle at 0x04; rising-edge modes (TND, MIDI) stay at INIT=0. */
    if (dev_id == SND2LPT_DEV_OPL2 || dev_id == SND2LPT_DEV_OPL3 || dev_id == SND2LPT_DEV_CMS ||
        dev_id == SND2LPT_DEV_SID  || dev_id == SND2LPT_DEV_AY ||
        dev_id == SND2LPT_DEV_STEREO || dev_id == SND2LPT_DEV_DSS) {
        CORE_OUTB(c, (s2l_u16)(c->lpt_port + 2u), SND2LPT_CTRL_IDLE);
    }
}

void snd2lpt_switch_begin(snd2lpt_core_t *c, s2l_u8 dev_id) {
    if (dev_id >= SND2LPT_DEV_COUNT) {
        return;
    }
    c->switch_target = dev_id;
    c->switch_phase  = 1u;
    CORE_OUTB(c, c->lpt_port, snd2lpt_pcvx_byte(dev_id));
    CORE_OUTB(c, (s2l_u16)(c->lpt_port + 2u), SND2LPT_CTRL_SEND);
}

int snd2lpt_switch_step(snd2lpt_core_t *c) {
    if (c->switch_phase == 1u) {
        CORE_OUTB(c, c->lpt_port, 0x00u);
        CORE_OUTB(c, (s2l_u16)(c->lpt_port + 2u), SND2LPT_CTRL_CLEAR);
        c->switch_phase = 2u;
        return 1;
    }
    if (c->switch_phase == 2u) {
        snd2lpt_core_reset_chips(c);
        c->hw_mode      = c->switch_target;
        c->switch_phase = 0u;
        snd2lpt_park_ctrl(c, c->hw_mode);
        return 0;
    }
    return 0;
}

/* ---------------- DB25 pin test ---------------- */

static void drive_pins(snd2lpt_core_t *c, s2l_u16 levels) {
    CORE_OUTB(c, c->lpt_port, (s2l_u8)levels);
    CORE_OUTB(c, (s2l_u16)(c->lpt_port + 2u), (s2l_u8)((levels >> 8) ^ SND2LPT_CTRL_CLEAR));
}

static s2l_u16 pin_pattern(unsigned n) {
    s2l_u16 value = n < 2 ? 0 : (s2l_u16)(1u << ((n - 2) / 2));
    return (n & 1) ? value ^ 0xFFFu : value;
}

/* The command has two low lines. Retry each possible exchange of one
 * low line and one high line so crossed inputs can still enter the test. */
static s2l_u16 pin_command(unsigned attempt) {
    unsigned high;
    if (!attempt) return 0x5FFu;
    high = (attempt - 1) % 10;
    if (high == 9) high = 10;
    return (s2l_u16)(0xFFFu ^ (attempt <= 10 ? 0x200u : 0x800u) ^ (1u << high));
}

static s2l_u16 read_pins(snd2lpt_core_t *c, snd2lpt_pins_t *t, unsigned n) {
    static const s2l_u8 bits[] = {0x40, 0x80, 0x20, 0x10, 0x08};
    static const s2l_u8 pin[] = {0,0,0,11,0,12,13,0,0,15,10,0,10,0,0,0};
    s2l_u16 echo[5], sample = 0xFFFFu;
    s2l_u8 data = (s2l_u8)pin_pattern(n);
    unsigned i, j, delay;
    for (i = 0; i < 5; ++i) echo[i] = 0;
    for (i = 0; i < 16; ++i) {
        s2l_u8 status;
        data ^= 0xFFu;
        CORE_OUTB(c, c->lpt_port, data);
        for (delay = 0; delay < 32; ++delay) (void)CORE_INB(c, (s2l_u16)(c->lpt_port + 1));
        status = CORE_INB(c, (s2l_u16)(c->lpt_port + 1)) ^ 0x80u;
        for (j = 0; j < 5; ++j) {
            if (status & bits[j]) echo[j] |= (s2l_u16)(1u << i);
        }
    }
    for (j = 0; j < 5; ++j) {
        unsigned tag = echo[j] >> 12;
        s2l_u8 source = pin[tag];
        if (!source) {
            t->source[j] = 0;
            continue;
        }
        if (!n && !t->paths) t->paths = tag == 12 ? 1 : 3;
        if (!n && source >= 12) t->paths = 5;
        if (sample == 0xFFFFu) sample = echo[j] & 0xFFFu;
        if (!n) t->source[j] = source;
        if (t->source[j] != source || sample != (echo[j] & 0xFFFu)) t->source[j] = 0;
    }
    return sample;
}

/* Return the delay until the next timer callback. No wait holds the VMM. */
s2l_u16 snd2lpt_pin_step(snd2lpt_core_t *c, snd2lpt_pins_t *t) {
    unsigned n;
    if (t->phase == 0) {
        drive_pins(c, pin_command(t->attempt));
    } else if (t->phase == 1) {
        drive_pins(c, 0);
    } else if (t->phase < 28) {
        n = t->phase - 2;
        t->sample[n] = read_pins(c, t, n);
        if (!n && !t->paths && t->attempt < 20) {
            ++t->attempt;
            drive_pins(c, pin_command(t->attempt));
            t->phase = 1;
            return 25;
        }
        if (n == 25 || t->sample[n] == 0xFFFFu) {
            drive_pins(c, 0);
            t->phase = 28;
            return 650; /* Firmware exits echo mode after 600 ms of inactivity. */
        }
        drive_pins(c, pin_pattern(n + 1));
    } else {
        t->phase = 0;
        return 0;
    }
    ++t->phase;
    return 25;
}

static void lpt_write_pulse(snd2lpt_core_t *c, s2l_u8 data, s2l_u8 pre, s2l_u8 strobe) {
    s2l_u16 base = c->lpt_port;
    s2l_u16 ctrl = (s2l_u16)(base + 2u);
    CORE_OUTB(c, base, data);
    if (pre != 0u) {
        CORE_OUTB(c, ctrl, pre);
    }
    CORE_OUTB(c, ctrl, strobe);
    (void)CORE_INB(c, ctrl);
    CORE_OUTB(c, ctrl, SND2LPT_CTRL_IDLE);
}

/* OPL3 adds a second address port. Both data ports use the last selected register. */
s2l_u8 snd2lpt_io_opl2(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val) {
    if (!is_out) {
        return (off == 0u || off == 2u) ? c->opl_status : 0xFFu;
    }
    if (off == 0u) {
        c->opl_addr = val;
        lpt_write_pulse(c, val, 0x0Du, 0x09u);
    } else if (off == 2u) {
        c->opl_addr = 0u; /* Upper-bank 04 controls pairing, not timers. */
        lpt_write_pulse(c, val, 0x05u, 0x01u);
    } else if (off == 1u || off == 3u) {
        if (c->opl_addr == 0x04u) {
            if (val & 0x80u) {
                c->opl_status = 0u;
            } else {
                if ((val & 0x01u) && !(val & 0x40u)) {
                    c->opl_status |= 0xC0u;
                }
                if ((val & 0x02u) && !(val & 0x20u)) {
                    c->opl_status |= 0xA0u;
                }
            }
        }
        lpt_write_pulse(c, val, 0x0Cu, 0x08u);
    }
    return 0xFFu;
}

/* Mode 5: TNDLPT / Tandy 3-Voice (base+0). */
s2l_u8 snd2lpt_io_tnd(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val) {
    s2l_u16 base = c->lpt_port;
    s2l_u16 stat = (s2l_u16)(base + 1u);
    s2l_u16 ctrl = (s2l_u16)(base + 2u);
    s2l_u16 n;
    (void)off;
    if (!is_out) {
        return 0xFFu;
    }
    CORE_OUTB(c, base, val);
    CORE_OUTB(c, ctrl, 0x08u); /* INIT=0, STROBE=1 */
    (void)CORE_INB(c, ctrl);
    CORE_OUTB(c, ctrl, 0x0Cu); /* INIT=1 rising edge */
    for (n = 0u; n < 64u; n++) {
        if ((CORE_INB(c, stat) & 0x40u) == 0u) {
            break;
        }
    }
    for (n = 0u; n < 200u; n++) {
        if ((CORE_INB(c, stat) & 0x40u) != 0u) {
            break;
        }
    }
    return 0xFFu;
}

/* Mode 6: CMSLPT / Game Blaster (base+0..15). */
s2l_u8 snd2lpt_io_cms(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val) {
    static const s2l_u8 pre_tbl[4]    = { 0x0Du, 0x0Cu, 0x07u, 0x06u };
    static const s2l_u8 strobe_tbl[4] = { 0x09u, 0x08u, 0x03u, 0x02u };
    if (!is_out) {
        if (off == 4u) {
            return 0x7Fu;
        }
        if (off == 0x0Au || off == 0x0Bu) {
            return c->cms_detect;
        }
        return 0xFFu;
    }
    if (off <= 3u) {
        lpt_write_pulse(c, val, pre_tbl[off], strobe_tbl[off]);
    } else if (off == 6u || off == 7u) {
        c->cms_detect = val;
    }
    return 0xFFu;
}

/* Direct Mode 7 wire transfer: INIT rises with PF0=0 for data or PF0=1 for cmd. */
void snd2lpt_midi_send_raw_byte(snd2lpt_core_t *c, s2l_u8 byte, int is_cmd) {
    s2l_u16 base = c->lpt_port;
    s2l_u16 ctrl = (s2l_u16)(base + 2u);
    s2l_u8  bl   = is_cmd ? 0x00u : 0x01u;
    CORE_OUTB(c, base, byte);
    CORE_OUTB(c, ctrl, bl);
    (void)CORE_INB(c, ctrl);
    CORE_OUTB(c, ctrl, (s2l_u8)(bl | 0x04u));
}

void mpu401_send(mpu401_t *mpu, uint16_t word) {
    snd2lpt_core_t *c = (snd2lpt_core_t *)((char *)mpu - offsetof(snd2lpt_core_t, mpu));
    snd2lpt_midi_send_raw_byte(c, (s2l_u8)word, word >> 8);
}

s2l_u8 snd2lpt_io_midi(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val) {
    s2l_u16 op, result;
    if (off > 1u) return 0xFFu;
    op = (s2l_u16)((is_out ? MPU_WRITE : MPU_READ) + off);
    result = mpu401_io(&c->mpu, op, val);
    c->mpu_flags = result & (MPU_IRQ | MPU_TIMER);
    return (s2l_u8)result;
}

/* Mode 8: Innovation SSI-2001 / MOS 6581 SID (base+0..31). */
s2l_u8 snd2lpt_io_sid(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val) {
    if (!is_out) {
        if (off < 0x19u) {
            return c->sid_last_bus;
        }
        if (off <= 0x1Au) {
            return 0xFFu;
        }
        if (off == 0x1Bu) {
            s2l_u8 ctrl = c->sid_v3_ctrl;
            s2l_u8 osc;
            if ((ctrl & 0x08u) || !(ctrl & 0xF0u) ||
                ((c->sid_v3_flo | c->sid_v3_fhi) == 0u)) {
                return 0x00u;
            }
            osc = (s2l_u8)(c->sid_osc3 + (c->sid_v3_fhi | 0x0Du));
            if (ctrl & 0x80u) {
                osc = (s2l_u8)(((osc << 1) | (osc >> 7)) ^ 0x5Au);
            }
            c->sid_osc3 = osc;
            return osc;
        }
        if (off == 0x1Cu) {
            return (c->sid_v3_ctrl & 0x01u) ? 0xFFu : 0x00u;
        }
        return 0x00u;
    }
    if (off <= 0x18u) {
        c->sid_last_bus = val;
        if (off == 0x0Eu) {
            c->sid_v3_flo = val;
        } else if (off == 0x0Fu) {
            c->sid_v3_fhi = val;
        } else if (off == 0x12u) {
            c->sid_v3_ctrl = val;
        }
        lpt_write_pulse(c, (s2l_u8)off, 0x05u, 0x0Du);
        lpt_write_pulse(c, val, 0x00u, 0x0Cu);
    }
    return 0xFFu;
}

s2l_u8 snd2lpt_io_sid_ent(int is_out, s2l_u8 val) {
    (void)val;
    return is_out ? 0xFFu : 0xA5u;
}

/* Mode 9: Covox Sound Master / Dual AY8930 (base+0..15). */
s2l_u8 snd2lpt_io_ay(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val) {
    if (!is_out) {
        if (off == 1u) {
            s2l_u8 idx = c->ay_index;
            if (idx > 15u) {
                return idx;
            }
            if (idx != 13u && (c->ay_mode & 0x0Eu) == 0x0Au && (c->ay_mode & 0x01u)) {
                return c->ay_regs[idx + 16u];
            }
            if (idx == 14u) {
                s2l_u8 r = c->ay_regs[14];
                if (r == 0xFFu || (c->ay_regs[7] & 0x40u)) {
                    return r;
                }
                return 0x00u;
            }
            if (idx == 15u) {
                s2l_u8 r = c->ay_regs[15];
                if (r == 0xFFu || (c->ay_regs[7] & 0x80u)) {
                    return r;
                }
                return 0xF0u;
            }
            return c->ay_regs[idx];
        }
        if (off == 4u || off == 5u || off == 14u) {
            return 0xFFu;
        }
        return 0x00u;
    }

    if (off == 0u) {
        c->ay_index = val;
        lpt_write_pulse(c, val, 0x05u, 0x0Du);
    } else if (off == 1u) {
        s2l_u8 idx = c->ay_index;
        s2l_u8 stored = val;
        if (idx <= 15u) {
            if (idx == 13u) {
                s2l_u8 old_exp = (s2l_u8)((c->ay_mode & 0x0Eu) == 0x0Au);
                s2l_u8 new_mode = (s2l_u8)(val >> 4);
                s2l_u8 new_exp = (s2l_u8)((new_mode & 0x0Eu) == 0x0Au);
                c->ay_mode = new_mode;
                if (old_exp != new_exp) {
                    s2l_u8 i;
                    for (i = 0u; i < 13u; i++) {
                        c->ay_regs[i] = 0u;
                        c->ay_regs[i + 16u] = 0u;
                    }
                }
                if (!new_exp) {
                    stored &= 0x0Fu;
                }
                c->ay_regs[13] = stored;
            } else if ((c->ay_mode & 0x0Eu) == 0x0Au) {
                s2l_u8 bank_off = (c->ay_mode & 0x01u) ? 16u : 0u;
                c->ay_regs[idx + bank_off] = stored;
            } else {
                if (idx == 1u || idx == 3u || idx == 5u) {
                    stored &= 0x0Fu;
                } else if (idx == 6u || idx == 8u || idx == 9u || idx == 10u) {
                    stored &= 0x1Fu;
                }
                c->ay_regs[idx] = stored;
            }
        }
        lpt_write_pulse(c, val, 0x00u, 0x0Cu);
    } else if (off == 2u || off == 15u) {
        lpt_write_pulse(c, val, 0x05u, 0x01u);
    }
    return 0xFFu;
}

s2l_u8 snd2lpt_io_dispatch(snd2lpt_core_t *c, s2l_u8 mode, s2l_u16 off, int is_out, s2l_u8 val) {
    switch (mode) {
    case SND2LPT_DEV_OPL2:
    case SND2LPT_DEV_OPL3: return snd2lpt_io_opl2(c, off, is_out, val);
    case SND2LPT_DEV_TND:  return snd2lpt_io_tnd(c, off, is_out, val);
    case SND2LPT_DEV_CMS:  return snd2lpt_io_cms(c, off, is_out, val);
    case SND2LPT_DEV_MT32:
    case SND2LPT_DEV_CM32L:
    case SND2LPT_DEV_MIDI: return snd2lpt_io_midi(c, off, is_out, val);
    case SND2LPT_DEV_SID:  return snd2lpt_io_sid(c, off, is_out, val);
    case SND2LPT_DEV_AY:   return snd2lpt_io_ay(c, off, is_out, val);
    default:               return 0xFFu;
    }
}

/* ---------------- MIDI stream helpers ---------------- */

void snd2lpt_midi_send_bytes(snd2lpt_core_t *c, const s2l_u8 *buf, s2l_u16 len) {
    s2l_u16 i;
    for (i = 0u; i < len; i++) {
        snd2lpt_midi_send_raw_byte(c, buf[i], 0);
    }
}

void snd2lpt_midi_reset(snd2lpt_core_t *c) {
    mpu401_io(&c->mpu, MPU_INIT, 0);
    c->mpu.uart = 1u;
    c->mpu_flags = 0;
    snd2lpt_midi_send_raw_byte(c, 0xFFu, 1);
    snd2lpt_midi_send_raw_byte(c, 0x3Fu, 1);
}

/* ---------------- Wave PCM ring buffer & resampler ---------------- */

void snd2lpt_wave_set_out_rate(snd2lpt_wave_t *w, s2l_u32 out_rate) {
    s2l_u32 whole;
    s2l_u32 rem;
    if (out_rate == 0u) {
        out_rate = SND2LPT_RTC_8192;
    }
    w->out_rate = out_rate;
    whole = w->sample_rate / out_rate;
    rem   = w->sample_rate % out_rate;
    w->phase_step = (whole << 16) + ((rem << 16) / out_rate);
}

void snd2lpt_wave_open(snd2lpt_wave_t *w, s2l_u32 sample_rate, s2l_u8 channels,
                       s2l_u8 bits_per_sample, s2l_u32 out_rate) {
    s2l_u8 *ring = w->ring;
    s2l_memset(w, 0, sizeof(*w));
    w->ring = ring;
    if (channels != 2u) {
        channels = 1u;
    }
    if (bits_per_sample != 16u) {
        bits_per_sample = 8u;
    }
    if (sample_rate < 4000u) {
        sample_rate = 8000u;
    }
    w->sample_rate     = sample_rate;
    w->channels        = channels;
    w->bits_per_sample = bits_per_sample;
    w->frame_bytes     = (s2l_u8)(channels * (bits_per_sample / 8u));
    snd2lpt_wave_set_out_rate(w, out_rate);
    w->cur_left   = 0x80u;
    w->cur_right  = 0x80u;
    w->has_sample = 0u;
}

void snd2lpt_wave_reset(snd2lpt_wave_t *w) {
    w->head       = 0u;
    w->tail       = 0u;
    w->phase_acc  = 0u;
    w->playing    = 0u;
    w->cur_left   = 0x80u;
    w->cur_right  = 0x80u;
    w->has_sample = 0u;
}

s2l_u32 snd2lpt_wave_buffered(const snd2lpt_wave_t *w) {
    return (w->head - w->tail);
}

s2l_u32 snd2lpt_wave_write(snd2lpt_wave_t *w, const s2l_u8 *data, s2l_u32 len) {
    s2l_u32 free_bytes, count, pos, first;
    if (!w->ring) return 0u;
    free_bytes = SND2LPT_WAVE_RING_SIZE - (w->head - w->tail);
    count = (len < free_bytes) ? len : free_bytes;
    if (w->frame_bytes > 1u) {
        count &= ~(s2l_u32)(w->frame_bytes - 1u);
    }
    if (!count) return 0u;
    pos = w->head & SND2LPT_WAVE_RING_MASK;
    first = SND2LPT_WAVE_RING_SIZE - pos;
    if (first > count) first = count;
    s2l_memcpy(w->ring + pos, data, first);
    if (count > first) s2l_memcpy(w->ring, data + first, count - first);
    w->head += count;
    return count;
}

static void wave_pop_one(snd2lpt_wave_t *w) {
    s2l_u32 t = w->tail;
    s2l_u8  l, r;
    if (w->bits_per_sample == 8u) {
        l = w->ring[t & SND2LPT_WAVE_RING_MASK];
        r = (w->channels == 2u) ? w->ring[(t + 1u) & SND2LPT_WAVE_RING_MASK] : l;
    } else {
        l = (s2l_u8)(w->ring[(t + 1u) & SND2LPT_WAVE_RING_MASK] ^ 0x80u);
        r = (w->channels == 2u)
            ? (s2l_u8)(w->ring[(t + 3u) & SND2LPT_WAVE_RING_MASK] ^ 0x80u) : l;
    }
    w->cur_left   = l;
    w->cur_right  = r;
    w->tail      += w->frame_bytes;
    w->bytes_played += w->frame_bytes;
    w->has_sample = 1u;
}

int snd2lpt_wave_next_frame(snd2lpt_wave_t *w, s2l_u8 *out_l, s2l_u8 *out_r) {
    if (!w->playing || !w->ring || w->frame_bytes == 0u) {
        *out_l = 0x80u;
        *out_r = 0x80u;
        return 0;
    }
    if (!w->has_sample) {
        if (snd2lpt_wave_buffered(w) < w->frame_bytes) {
            *out_l = 0x80u;
            *out_r = 0x80u;
            return 0;
        }
        wave_pop_one(w);
    } else {
        w->phase_acc += w->phase_step;
        while (w->phase_acc >= 0x10000u) {
            w->phase_acc -= 0x10000u;
            if (snd2lpt_wave_buffered(w) >= w->frame_bytes) {
                wave_pop_one(w);
            } else {
                w->cur_left  = 0x80u;
                w->cur_right = 0x80u;
                w->has_sample = 0u;
                break;
            }
        }
    }
    *out_l = w->cur_left;
    *out_r = w->cur_right;
    return 1;
}

void snd2lpt_wave_tick_covox(snd2lpt_core_t *c) {
    s2l_u8 l, r;
    if (snd2lpt_wave_next_frame(&c->wave, &l, &r)) {
        s2l_u8 mono = (s2l_u8)(((s2l_u16)l + (s2l_u16)r) >> 1);
        CORE_OUTB(c, c->lpt_port, mono);
    }
}

void snd2lpt_wave_tick_stereo(snd2lpt_core_t *c) {
    s2l_u8 l, r;
    if (snd2lpt_wave_next_frame(&c->wave, &l, &r)) {
        s2l_u16 base = c->lpt_port;
        s2l_u16 ctrl = (s2l_u16)(base + 2u);
        /* AUTOFEED rising edge latches left sample; STROBE rising edge latches right. */
        CORE_OUTB(c, base, l);
        CORE_OUTB(c, ctrl, 0x06u);
        CORE_OUTB(c, ctrl, 0x04u);
        CORE_OUTB(c, base, r);
        CORE_OUTB(c, ctrl, 0x05u);
        CORE_OUTB(c, ctrl, 0x04u);
    }
}

void snd2lpt_wave_tick_dss(snd2lpt_core_t *c) {
    s2l_u16 base = c->lpt_port;
    s2l_u16 stat = (s2l_u16)(base + 1u);
    s2l_u16 ctrl = (s2l_u16)(base + 2u);
    s2l_u8  i;
    for (i = 0u; i < 16u; i++) {
        s2l_u8 l, r;
        if ((CORE_INB(c, stat) & 0x40u) != 0u) {
            break;
        }
        if (!snd2lpt_wave_next_frame(&c->wave, &l, &r)) {
            break;
        }
        CORE_OUTB(c, base, (s2l_u8)(((s2l_u16)l + (s2l_u16)r) >> 1));
        /* SELIN rising edge pushes one byte into the DSS FIFO. */
        CORE_OUTB(c, ctrl, 0x0Cu);
        CORE_OUTB(c, ctrl, 0x04u);
    }
}

#endif /* SND2LPT_USER_ONLY */

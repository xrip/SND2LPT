/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <windows.h>
#include "ini_cfg.h"
#include "snd2lpt_core.h"

static const char INI_FILE[] = "SYSTEM.INI";
static const char INI_SECT[] = "SND2LPT";

const char *snd2lpt_dev_name(s2l_u8 mode) {
    switch (mode) {
    case SND2LPT_DEV_COVOX:  return "Covox Speech Thing";
    case SND2LPT_DEV_STEREO: return "Stereo-On-1";
    case SND2LPT_DEV_FTL:    return "FTL Sound Adapter";
    case SND2LPT_DEV_DSS:    return "Disney Sound Source";
    case SND2LPT_DEV_OPL2:   return "AdLib / OPL2LPT (YM3812)";
    case SND2LPT_DEV_OPL3:   return "OPL3LPT (YMF262, RP2040)";
    case SND2LPT_DEV_TND:    return "Tandy 3-Voice (TNDLPT)";
    case SND2LPT_DEV_CMS:    return "Game Blaster (CMSLPT)";
    case SND2LPT_DEV_MIDI:   return "General MIDI (DreamBlaster S2P)";
    case SND2LPT_DEV_MT32:   return "Roland MT-32 (RP2040 LA)";
    case SND2LPT_DEV_CM32L:  return "Roland CM-32L (RP2040 LA)";
    case SND2LPT_DEV_SID:    return "Innovation SSI-2001 (SID)";
    case SND2LPT_DEV_AY:     return "Sound Master / Dual AY8930";
    case SND2LPT_DEV_OFF:    return "Off (Real Hardware)";
    default:                 return "Unknown";
    }
}

const char *snd2lpt_dev_short_name(s2l_u8 mode) {
    switch (mode) {
    case SND2LPT_DEV_COVOX:  return "COVOX";
    case SND2LPT_DEV_STEREO: return "STEREO";
    case SND2LPT_DEV_FTL:    return "FTL";
    case SND2LPT_DEV_DSS:    return "DSS";
    case SND2LPT_DEV_OPL2:   return "OPL2";
    case SND2LPT_DEV_OPL3:   return "OPL3";
    case SND2LPT_DEV_TND:    return "TND";
    case SND2LPT_DEV_CMS:    return "CMS";
    case SND2LPT_DEV_MIDI:   return "MIDI";
    case SND2LPT_DEV_MT32:   return "MT32";
    case SND2LPT_DEV_CM32L:  return "CM32L";
    case SND2LPT_DEV_SID:    return "SID";
    case SND2LPT_DEV_AY:     return "AY";
    case SND2LPT_DEV_OFF:    return "OFF";
    default:                 return "?";
    }
}

s2l_u16 snd2lpt_parse_hex16(const char *s, s2l_u16 fallback) {
    s2l_u32 val = 0u;
    int got = 0;
    if (!s) {
        return fallback;
    }
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }
    while (*s) {
        char ch = *s++;
        s2l_u32 d;
        if (ch >= '0' && ch <= '9') {
            d = (s2l_u32)(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            d = (s2l_u32)(ch - 'a' + 10);
        } else if (ch >= 'A' && ch <= 'F') {
            d = (s2l_u32)(ch - 'A' + 10);
        } else {
            break;
        }
        val = (val << 4) | d;
        got = 1;
    }
    return got ? (s2l_u16)(val & 0xFFFFu) : fallback;
}

void snd2lpt_fmt_hex16(char *out, s2l_u16 val) {
    static const char hex[] = "0123456789ABCDEF";
    int started = 0;
    int shift;
    char *p = out;
    for (shift = 12; shift >= 0; shift -= 4) {
        int nib = (val >> shift) & 0x0F;
        if (nib != 0 || started || shift == 0) {
            *p++ = hex[nib];
            started = 1;
        }
    }
    *p = '\0';
}

void snd2lpt_fmt_dec(char *out, s2l_u32 val) {
    char tmp[16];
    int n = 0;
    int i;
    if (val == 0u) {
        out[0] = '0';
        out[1] = '\0';
        return;
    }
    while (val > 0u) {
        tmp[n++] = (char)('0' + (val % 10u));
        val /= 10u;
    }
    for (i = 0; i < n; i++) {
        out[i] = tmp[n - 1 - i];
    }
    out[n] = '\0';
}

static s2l_u16 ini_get_hex(const char *key, s2l_u16 fallback) {
    char buf[32];
    GetPrivateProfileString(INI_SECT, key, "", buf, sizeof(buf), INI_FILE);
    return snd2lpt_parse_hex16(buf, fallback);
}

static void ini_set_hex(const char *key, s2l_u16 val) {
    char buf[16];
    snd2lpt_fmt_hex16(buf, val);
    WritePrivateProfileString(INI_SECT, key, buf, INI_FILE);
}

static void ini_set_dec(const char *key, s2l_u32 val) {
    char buf[16];
    snd2lpt_fmt_dec(buf, val);
    WritePrivateProfileString(INI_SECT, key, buf, INI_FILE);
}

void snd2lpt_ini_load(snd2lpt_config_t *cfg) {
    s2l_u16 flags = 0u;
    UINT mode;
    UINT rate;

    snd2lpt_config_defaults(cfg);
    cfg->lpt_port      = ini_get_hex("LptPort", cfg->lpt_port);
    cfg->enabled_mask  = (s2l_u16)(ini_get_hex("EnabledMask", cfg->enabled_mask) & SND2LPT_DEFAULT_MASK);
    cfg->port_opl2     = ini_get_hex("Opl2Port", cfg->port_opl2);
    cfg->port_tnd      = ini_get_hex("TndPort", cfg->port_tnd);
    cfg->port_cms      = ini_get_hex("CmsPort", cfg->port_cms);
    cfg->port_midi     = ini_get_hex("MidiPort", cfg->port_midi);
    cfg->port_sid      = ini_get_hex("SidPort", cfg->port_sid);
    cfg->port_ay       = ini_get_hex("AyPort", cfg->port_ay);

    mode = GetPrivateProfileInt(INI_SECT, "Mode", cfg->active_mode, INI_FILE);
    cfg->active_mode = (mode < SND2LPT_DEV_COUNT) ? (s2l_u8)mode : SND2LPT_DEV_OFF;

    mode = GetPrivateProfileInt(INI_SECT, "WaveDac", cfg->wave_dac_mode, INI_FILE);
    if (mode == SND2LPT_WAVE_COVOX || mode == SND2LPT_WAVE_STEREO || mode == SND2LPT_WAVE_DSS) {
        cfg->wave_dac_mode = (s2l_u8)mode;
    }

    rate = GetPrivateProfileInt(INI_SECT, "WaveRate", cfg->wave_rtc_rate, INI_FILE);
    cfg->wave_rtc_rate = (rate >= SND2LPT_RTC_16384) ? SND2LPT_RTC_16384 : SND2LPT_RTC_8192;

    if (GetPrivateProfileInt(INI_SECT, "AutoMidi", 0, INI_FILE)) {
        flags |= SND2LPT_FLAG_AUTO_MIDI;
    }
    if (GetPrivateProfileInt(INI_SECT, "AutoWave", 0, INI_FILE)) {
        flags |= SND2LPT_FLAG_AUTO_WAVE;
    }
    if (GetPrivateProfileInt(INI_SECT, "SidEnt", 0, INI_FILE)) {
        flags |= SND2LPT_FLAG_SID_ENT;
    }
    cfg->flags = flags;
}

void snd2lpt_ini_save(const snd2lpt_config_t *cfg) {
    ini_set_hex("LptPort", cfg->lpt_port);
    ini_set_dec("Mode", cfg->active_mode);
    ini_set_hex("EnabledMask", (s2l_u16)(cfg->enabled_mask & SND2LPT_DEFAULT_MASK));
    ini_set_hex("Opl2Port", cfg->port_opl2);
    ini_set_hex("TndPort", cfg->port_tnd);
    ini_set_hex("CmsPort", cfg->port_cms);
    ini_set_hex("MidiPort", cfg->port_midi);
    ini_set_hex("SidPort", cfg->port_sid);
    ini_set_hex("AyPort", cfg->port_ay);
    ini_set_dec("WaveDac", cfg->wave_dac_mode);
    ini_set_dec("WaveRate", cfg->wave_rtc_rate);
    ini_set_dec("AutoMidi", (cfg->flags & SND2LPT_FLAG_AUTO_MIDI) ? 1u : 0u);
    ini_set_dec("AutoWave", (cfg->flags & SND2LPT_FLAG_AUTO_WAVE) ? 1u : 0u);
    ini_set_dec("SidEnt",   (cfg->flags & SND2LPT_FLAG_SID_ENT)   ? 1u : 0u);
}

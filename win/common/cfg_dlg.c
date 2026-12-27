/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "cfg_dlg.h"
#include "cfg_res.h"
#include "ini_cfg.h"

static void set_hex_field(HWND hDlg, int id, s2l_u16 val) {
    char buf[16];
    snd2lpt_fmt_hex16(buf, val);
    SetDlgItemText(hDlg, id, buf);
}

static s2l_u16 get_hex_field(HWND hDlg, int id, s2l_u16 fallback) {
    char buf[32];
    GetDlgItemText(hDlg, id, buf, sizeof(buf));
    return snd2lpt_parse_hex16(buf, fallback);
}

void snd2lpt_dlg_init_combos(HWND hDlg) {
    SendDlgItemMessage(hDlg, IDC_LPT_COMBO, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"LPT1 (378)");
    SendDlgItemMessage(hDlg, IDC_LPT_COMBO, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"LPT2 (278)");
    SendDlgItemMessage(hDlg, IDC_LPT_COMBO, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"LPT3 (3BC)");
    SendDlgItemMessage(hDlg, IDC_LPT_COMBO, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Custom");

    SendDlgItemMessage(hDlg, IDC_WAVE_DAC, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Covox (8-bit mono)");
    SendDlgItemMessage(hDlg, IDC_WAVE_DAC, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Stereo-On-1 (8-bit stereo)");
    SendDlgItemMessage(hDlg, IDC_WAVE_DAC, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"DSS (7 kHz FIFO)");

    SendDlgItemMessage(hDlg, IDC_WAVE_RATE, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"8192 Hz (RTC IRQ8)");
    SendDlgItemMessage(hDlg, IDC_WAVE_RATE, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"16384 Hz (RTC IRQ8)");
}

void snd2lpt_dlg_load(HWND hDlg, const snd2lpt_config_t *cfg, s2l_u16 supported) {
    int i;
    int lpt_sel = 3;

    if (cfg->lpt_port == 0x0378u) lpt_sel = 0;
    else if (cfg->lpt_port == 0x0278u) lpt_sel = 1;
    else if (cfg->lpt_port == 0x03BCu) lpt_sel = 2;

    SendDlgItemMessage(hDlg, IDC_LPT_COMBO, CB_SETCURSEL, lpt_sel, 0L);
    set_hex_field(hDlg, IDC_LPT_CUSTOM, cfg->lpt_port);

    for (i = 0; i < (int)SND2LPT_DEV_COUNT; i++) {
        EnableWindow(GetDlgItem(hDlg, IDC_EN_COVOX + i), (supported & (1u << i)) != 0);
        CheckDlgButton(hDlg, IDC_EN_COVOX + i, (cfg->enabled_mask & supported & (1u << i)) != 0);
    }
    EnableWindow(GetDlgItem(hDlg, IDC_PORT_OPL2), (supported & ((1u << SND2LPT_DEV_OPL2) | (1u << SND2LPT_DEV_OPL3))) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_PORT_TND), (supported & (1u << SND2LPT_DEV_TND)) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_PORT_CMS), (supported & (1u << SND2LPT_DEV_CMS)) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_PORT_MIDI), (supported & SND2LPT_MIDI_MASK) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_PORT_SID), (supported & (1u << SND2LPT_DEV_SID)) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_SID_ENT), (supported & (1u << SND2LPT_DEV_SID)) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_PORT_AY), (supported & (1u << SND2LPT_DEV_AY)) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_AUTO_MIDI), (supported & SND2LPT_MIDI_MASK) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_WAVE_DAC), (supported & SND2LPT_WAVE_MASK) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_WAVE_RATE), (supported & SND2LPT_WAVE_MASK) != 0);
    EnableWindow(GetDlgItem(hDlg, IDC_AUTO_WAVE), (supported & SND2LPT_WAVE_MASK) != 0);

    set_hex_field(hDlg, IDC_PORT_OPL2, cfg->port_opl2);
    set_hex_field(hDlg, IDC_PORT_TND,  cfg->port_tnd);
    set_hex_field(hDlg, IDC_PORT_CMS,  cfg->port_cms);
    set_hex_field(hDlg, IDC_PORT_MIDI, cfg->port_midi);
    set_hex_field(hDlg, IDC_PORT_SID,  cfg->port_sid);
    set_hex_field(hDlg, IDC_PORT_AY,   cfg->port_ay);

    CheckDlgButton(hDlg, IDC_SID_ENT,   (cfg->flags & SND2LPT_FLAG_SID_ENT) ? 1 : 0);
    CheckDlgButton(hDlg, IDC_AUTO_MIDI, (cfg->flags & SND2LPT_FLAG_AUTO_MIDI) ? 1 : 0);
    CheckDlgButton(hDlg, IDC_AUTO_WAVE, (cfg->flags & SND2LPT_FLAG_AUTO_WAVE) ? 1 : 0);

    SendDlgItemMessage(hDlg, IDC_WAVE_DAC, CB_SETCURSEL,
        (cfg->wave_dac_mode == SND2LPT_WAVE_COVOX) ? 0 :
        (cfg->wave_dac_mode == SND2LPT_WAVE_DSS)   ? 2 : 1, 0L);
    SendDlgItemMessage(hDlg, IDC_WAVE_RATE, CB_SETCURSEL,
        (cfg->wave_rtc_rate >= SND2LPT_RTC_16384) ? 1 : 0, 0L);
}

void snd2lpt_dlg_save(HWND hDlg, snd2lpt_config_t *cfg) {
    int i;
    int lpt_sel  = (int)SendDlgItemMessage(hDlg, IDC_LPT_COMBO, CB_GETCURSEL, 0, 0L);
    int dac_sel  = (int)SendDlgItemMessage(hDlg, IDC_WAVE_DAC, CB_GETCURSEL, 0, 0L);
    int rate_sel = (int)SendDlgItemMessage(hDlg, IDC_WAVE_RATE, CB_GETCURSEL, 0, 0L);
    s2l_u16 mask  = cfg->enabled_mask;
    s2l_u16 flags = 0u;

    if (lpt_sel == 0) cfg->lpt_port = 0x0378u;
    else if (lpt_sel == 1) cfg->lpt_port = 0x0278u;
    else if (lpt_sel == 2) cfg->lpt_port = 0x03BCu;
    else cfg->lpt_port = get_hex_field(hDlg, IDC_LPT_CUSTOM, cfg->lpt_port);

    for (i = 0; i < (int)SND2LPT_DEV_COUNT; i++) {
        if (!IsWindowEnabled(GetDlgItem(hDlg, IDC_EN_COVOX + i))) continue;
        if (IsDlgButtonChecked(hDlg, IDC_EN_COVOX + i)) {
            mask |= (s2l_u16)(1u << i);
        } else {
            mask &= (s2l_u16)~(1u << i);
        }
    }
    cfg->enabled_mask = mask;

    cfg->port_opl2 = get_hex_field(hDlg, IDC_PORT_OPL2, cfg->port_opl2);
    cfg->port_tnd  = get_hex_field(hDlg, IDC_PORT_TND,  cfg->port_tnd);
    cfg->port_cms  = get_hex_field(hDlg, IDC_PORT_CMS,  cfg->port_cms);
    cfg->port_midi = get_hex_field(hDlg, IDC_PORT_MIDI, cfg->port_midi);
    cfg->port_sid  = get_hex_field(hDlg, IDC_PORT_SID,  cfg->port_sid);
    cfg->port_ay   = get_hex_field(hDlg, IDC_PORT_AY,   cfg->port_ay);

    if (IsDlgButtonChecked(hDlg, IDC_SID_ENT))   flags |= SND2LPT_FLAG_SID_ENT;
    if (IsDlgButtonChecked(hDlg, IDC_AUTO_MIDI)) flags |= SND2LPT_FLAG_AUTO_MIDI;
    if (IsDlgButtonChecked(hDlg, IDC_AUTO_WAVE)) flags |= SND2LPT_FLAG_AUTO_WAVE;
    cfg->flags = flags;

    cfg->wave_dac_mode = (dac_sel == 0) ? SND2LPT_WAVE_COVOX :
                         (dac_sel == 2) ? SND2LPT_WAVE_DSS   : SND2LPT_WAVE_STEREO;
    cfg->wave_rtc_rate = (rate_sel == 1) ? SND2LPT_RTC_16384 : SND2LPT_RTC_8192;
}

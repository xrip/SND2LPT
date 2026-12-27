/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "../common/mmddk16.h"
#include "../common/ini_cfg.h"
#include "../common/cfg_dlg.h"
#include "../common/cfg_res.h"
#include "vxd_client16.h"

extern snd2lpt_config_t g_drv_cfg;

BOOL CALLBACK _export SettingsDlgProc16(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_INITDIALOG: {
        snd2lpt_status_t st;
        snd2lpt_dlg_init_combos(hDlg);
        if (vxd16_get_status(&st) == SND2LPT_OK) {
            g_drv_cfg = st.config;
            if (st.conflict_port) {
                char msgbuf[64];
                char hex[8];
                snd2lpt_fmt_hex16(hex, st.conflict_port);
                lstrcpy(msgbuf, "Port conflict at 0x");
                lstrcat(msgbuf, hex);
                SetDlgItemText(hDlg, IDC_STATUS_TEXT, msgbuf);
            } else if (!st.supported_mask) {
                SetDlgItemText(hDlg, IDC_STATUS_TEXT, "No modes available. Check LPT and firmware.");
            } else {
                SetDlgItemText(hDlg, IDC_STATUS_TEXT, "VxD active");
            }
        } else {
            snd2lpt_ini_load(&g_drv_cfg);
            st.supported_mask = 0;
            SetDlgItemText(hDlg, IDC_STATUS_TEXT, "VxD not loaded");
        }
        snd2lpt_dlg_load(hDlg, &g_drv_cfg, st.supported_mask);
        return TRUE;
    }

    case WM_COMMAND:
        if (wParam == IDOK) {
            snd2lpt_status_t st;
            snd2lpt_dlg_save(hDlg, &g_drv_cfg);
            snd2lpt_ini_save(&g_drv_cfg);
            if (vxd16_is_connected()) {
                s2l_u16 rc = vxd16_set_config(&g_drv_cfg, &st);
                if (rc == SND2LPT_ERR_CONFLICT && st.conflict_port) {
                    char msgbuf[80];
                    char hex[8];
                    snd2lpt_fmt_hex16(hex, st.conflict_port);
                    lstrcpy(msgbuf, "Another driver owns port 0x");
                    lstrcat(msgbuf, hex);
                    lstrcat(msgbuf, ". Change the port or select Off.");
                    MessageBox(hDlg, msgbuf, "SND2LPT", MB_ICONEXCLAMATION | MB_OK);
                }
            }
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (wParam == IDCANCEL) {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

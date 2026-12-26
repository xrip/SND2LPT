/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "../common/mmddk16.h"
#include "../common/ini_cfg.h"
#include "../common/cfg_res.h"
#include "vxd_client16.h"

HINSTANCE g_hInst = NULL;
snd2lpt_config_t g_drv_cfg;

extern BOOL CALLBACK _export SettingsDlgProc16(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);
extern void drv_midi_cleanup(void);
extern void drv_wave_cleanup(void);

int CALLBACK LibMain(HINSTANCE hInst, WORD wDataSeg, WORD cbHeapSize, LPSTR lpszCmdLine) {
    (void)wDataSeg;
    (void)cbHeapSize;
    (void)lpszCmdLine;
    g_hInst = hInst;
    snd2lpt_ini_load(&g_drv_cfg);
    vxd16_connect();
    return 1;
}

int CALLBACK _export WEP(int bSystemExit) {
    (void)bSystemExit;
    drv_midi_cleanup();
    drv_wave_cleanup();
    return 1;
}

LRESULT CALLBACK _export DriverProc(DWORD dwDriverID, HDRVR hDriver, UINT uiMessage,
                                    LPARAM lParam1, LPARAM lParam2) {
    switch (uiMessage) {
    case DRV_LOAD:
        snd2lpt_ini_load(&g_drv_cfg);
        vxd16_connect();
        return 1L;

    case DRV_FREE:
        drv_midi_cleanup();
        drv_wave_cleanup();
        return 1L;

    case DRV_OPEN:
        return 1L;

    case DRV_CLOSE:
        return 1L;

    case DRV_ENABLE:
    case DRV_DISABLE:
        return 1L;

    case DRV_INSTALL:
    case DRV_REMOVE:
        return DRVCNF_OK;

    case DRV_QUERYCONFIGURE:
        return 1L;

    case DRV_CONFIGURE: {
        HWND hwndParent = (HWND)lParam1;
        int rc = DialogBox(g_hInst, MAKEINTRESOURCE(IDD_SETTINGS), hwndParent, (DLGPROC)SettingsDlgProc16);
        return (rc == IDOK) ? DRVCNF_OK : DRVCNF_CANCEL;
    }

    default:
        return DefDriverProc(dwDriverID, hDriver, uiMessage, lParam1, lParam2);
    }
}

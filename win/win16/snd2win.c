/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <windows.h>
#include <mmsystem.h>
#include "../common/snd2lpt_proto.h"
#include "../common/snd2lpt_core.h"
#include "../common/ini_cfg.h"
#include "../common/cfg_res.h"
#include "../common/status.h"
#include "../drv/vxd_client16.h"

#define IDI_SND2LPT      1
#define IDC_MODE_LIST    201
#define IDC_BTN_APPLY    202
#define IDC_BTN_SETTINGS 203
#define IDC_LBL_STATUS   204

#define IDM_MODE_OFF     1000
#define IDM_MODE_BASE    1010
#define IDM_AUTO_MIDI    1030
#define IDM_AUTO_WAVE    1031
#define IDM_SETTINGS     1040
#define IDM_OPEN_CTRL    1041
#define IDM_STATUS       1042
#define IDM_EXIT         1043
#define IDM_MIDI_BASE    2000
#define IDM_WAVE_BASE    2100

static const char APP_CLASS[] = "SND2LPT_Win16_Class";

HINSTANCE        g_hInst;
snd2lpt_config_t g_drv_cfg;
static snd2lpt_status_t g_st;
static HWND      g_hWnd;
static HWND      g_hList;
static HWND      g_hStatus;

extern BOOL CALLBACK _export SettingsDlgProc16(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);

BOOL snd2lpt_test_pins(BOOL start, snd2lpt_pins_t *pins) {
    s2l_u16 got = 0;
    return vxd16_call(SND2LPT_FN_PINS, &start, start ? 1 : 0, pins, sizeof(*pins), &got) == SND2LPT_OK &&
           got == sizeof(*pins);
}

static void refresh_state(void) {
    if (vxd16_get_status(&g_st) == SND2LPT_OK) {
        g_drv_cfg = g_st.config;
    } else {
        s2l_memset(&g_st, 0, sizeof(g_st));
        snd2lpt_ini_load(&g_drv_cfg);
        g_st.active_mode = g_drv_cfg.active_mode = SND2LPT_DEV_OFF;
        g_st.config      = g_drv_cfg;
    }
}

static int selectable(s2l_u8 mode) {
    return mode == SND2LPT_DEV_OFF ||
           (mode < SND2LPT_DEV_COUNT && (g_st.supported_mask & g_drv_cfg.enabled_mask & (1u << mode)));
}

static void update_ui(void) {
    char title[48];
    char status[96];
    char hex[8];
    int  sel = 0;

    lstrcpy(title, "SND2: ");
    lstrcat(title, snd2lpt_dev_short_name(g_drv_cfg.active_mode));
    SetWindowText(g_hWnd, title);

    if (g_drv_cfg.active_mode != SND2LPT_DEV_OFF) {
        sel = (int)g_drv_cfg.active_mode + 1;
    }
    if (g_hList) {
        SendMessage(g_hList, CB_SETCURSEL, sel, 0L);
        EnableWindow(GetDlgItem(g_hWnd, IDC_BTN_APPLY), TRUE);
    }
    if (g_hStatus) {
        lstrcpy(status, "LPT 0x");
        snd2lpt_fmt_hex16(hex, g_drv_cfg.lpt_port);
        lstrcat(status, hex);
        if (g_st.conflict_port) {
            lstrcat(status, " - CONFLICT 0x");
            snd2lpt_fmt_hex16(hex, g_st.conflict_port);
            lstrcat(status, hex);
        } else if (!vxd16_is_connected()) {
            lstrcat(status, " - No VxD");
        } else if (!g_st.supported_mask) {
            lstrcat(status, " - Check board or firmware");
        } else {
            lstrcat(status, " - VxD OK");
        }
        SetWindowText(g_hStatus, status);
    }
}

static void apply_mode(s2l_u8 mode) {
    if (!selectable(mode)) return;
    if (vxd16_is_connected()) {
        s2l_u16 rc = vxd16_set_mode(mode, &g_st);
        if (rc == SND2LPT_ERR_CONFLICT && g_st.conflict_port) {
            char msg[96];
            char hex[8];
            snd2lpt_fmt_hex16(hex, g_st.conflict_port);
            lstrcpy(msg, "Another driver owns port 0x");
            lstrcat(msg, hex);
            lstrcat(msg, ". Change the port in Settings.");
            MessageBox(g_hWnd, msg, "SND2LPT", MB_ICONEXCLAMATION | MB_OK);
        }
    }
    refresh_state();
    if (g_drv_cfg.active_mode == mode) snd2lpt_ini_save(&g_drv_cfg);
    update_ui();
}

static void populate_mode_combo(void) {
    int i;
    char label[64];
    char hex[8];
    SendMessage(g_hList, CB_RESETCONTENT, 0, 0L);
    SendMessage(g_hList, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Off (Real Hardware)");
    for (i = 0; i < (int)SND2LPT_DEV_COUNT; i++) {
        s2l_u16 p = snd2lpt_mode_port(&g_drv_cfg, (s2l_u8)i);
        wsprintf(label, "%d: %s", i, (LPSTR)snd2lpt_dev_name((s2l_u8)i));
        if (p) {
            snd2lpt_fmt_hex16(hex, p);
            lstrcat(label, " (0x");
            lstrcat(label, hex);
            lstrcat(label, ")");
        }
        SendMessage(g_hList, CB_ADDSTRING, 0, (LPARAM)(LPSTR)label);
    }
}

static void open_settings(void) {
    DLGPROC lpfn = MakeProcInstance((DLGPROC)SettingsDlgProc16, g_hInst);
    DialogBox(g_hInst, MAKEINTRESOURCE(IDD_SETTINGS), g_hWnd, lpfn);
    FreeProcInstance(lpfn);
    refresh_state();
    populate_mode_combo();
    update_ui();
}

static void rebuild_menus(HWND hWnd) {
    HMENU hOld  = GetMenu(hWnd);
    HMENU hBar  = CreateMenu();
    HMENU hMode = CreatePopupMenu();
    HMENU hWin  = CreatePopupMenu();
    HMENU hMidi = CreatePopupMenu();
    HMENU hWave = CreatePopupMenu();
    UINT  i;
    UINT  n;
    char  label[80];
    char  hex[8];
    s2l_u16 available;

    refresh_state();
    available = g_st.supported_mask & g_drv_cfg.enabled_mask;
    AppendMenu(hMode, MF_STRING | ((g_drv_cfg.active_mode == SND2LPT_DEV_OFF) ? MF_CHECKED : 0),
               IDM_MODE_OFF, "Off (Real Hardware)");
    AppendMenu(hMode, MF_SEPARATOR, 0, NULL);
    for (i = 0; i < SND2LPT_DEV_COUNT; i++) {
        UINT fl = MF_STRING;
        s2l_u16 p = snd2lpt_mode_port(&g_drv_cfg, (s2l_u8)i);
        if (!selectable((s2l_u8)i)) fl |= MF_GRAYED;
        else if (g_drv_cfg.active_mode == i)       fl |= MF_CHECKED;
        if (p) {
            snd2lpt_fmt_hex16(hex, p);
            wsprintf(label, "%u: %s (0x%s)", i, (LPSTR)snd2lpt_dev_name((s2l_u8)i), (LPSTR)hex);
        } else {
            wsprintf(label, "%u: %s", i, (LPSTR)snd2lpt_dev_name((s2l_u8)i));
        }
        AppendMenu(hMode, fl, IDM_MODE_BASE + i, label);
    }
    AppendMenu(hMode, MF_SEPARATOR, 0, NULL);
    AppendMenu(hMode, MF_STRING, IDM_EXIT, "E&xit");

    n = midiOutGetNumDevs();
    if (n > 16) n = 16;
    if (n == 0) {
        AppendMenu(hMidi, MF_STRING | MF_GRAYED, 0, "(No MIDI devices)");
    } else {
        for (i = 0; i < n; i++) {
            MIDIOUTCAPS caps;
            if (midiOutGetDevCaps(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                UINT fl = MF_STRING;
                if (!(available & SND2LPT_MIDI_MASK) && !lstrcmpi(caps.szPname, "SND2LPT General MIDI")) fl |= MF_GRAYED;
                AppendMenu(hMidi, fl, IDM_MIDI_BASE + i, caps.szPname);
            }
        }
    }
    n = waveOutGetNumDevs();
    if (n > 16) n = 16;
    if (n == 0) {
        AppendMenu(hWave, MF_STRING | MF_GRAYED, 0, "(No Wave devices)");
    } else {
        for (i = 0; i < n; i++) {
            WAVEOUTCAPS caps;
            if (waveOutGetDevCaps(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                UINT fl = MF_STRING;
                if (!(available & SND2LPT_WAVE_MASK) && !lstrcmpi(caps.szPname, "SND2LPT Wave DAC")) fl |= MF_GRAYED;
                AppendMenu(hWave, fl, IDM_WAVE_BASE + i, caps.szPname);
            }
        }
    }

    AppendMenu(hWin, MF_POPUP, (UINT)hMidi, "Windows MIDI Output");
    AppendMenu(hWin, MF_POPUP, (UINT)hWave, "Windows Wave Output");
    AppendMenu(hWin, MF_SEPARATOR, 0, NULL);
    AppendMenu(hWin, MF_STRING | ((available & SND2LPT_MIDI_MASK) ? 0 : MF_GRAYED) |
               ((g_drv_cfg.flags & SND2LPT_FLAG_AUTO_MIDI) ? MF_CHECKED : 0),
               IDM_AUTO_MIDI, "Auto-switch MIDI on playback");
    AppendMenu(hWin, MF_STRING | ((available & SND2LPT_WAVE_MASK) ? 0 : MF_GRAYED) |
               ((g_drv_cfg.flags & SND2LPT_FLAG_AUTO_WAVE) ? MF_CHECKED : 0),
               IDM_AUTO_WAVE, "Auto-switch Wave DAC on playback");
    AppendMenu(hWin, MF_SEPARATOR, 0, NULL);
    AppendMenu(hWin, MF_STRING, IDM_OPEN_CTRL, "Open Control Panel...");
    AppendMenu(hWin, MF_STRING, IDM_SETTINGS, "Settings...");
    AppendMenu(hWin, MF_STRING, IDM_STATUS, "Status / Test pins...");

    AppendMenu(hBar, MF_POPUP, (UINT)hMode, "&Mode");
    AppendMenu(hBar, MF_POPUP, (UINT)hWin, "&Windows");
    SetMenu(hWnd, hBar);
    if (hOld) {
        DestroyMenu(hOld);
    }
}

LRESULT CALLBACK _export MainWndProc16(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_hWnd = hWnd;
        g_hList = CreateWindow("COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL |
                               CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                               8, 8, 224, 150, hWnd, (HMENU)IDC_MODE_LIST, g_hInst, NULL);
        CreateWindow("BUTTON", "Apply", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                     240, 8, 52, 22, hWnd, (HMENU)IDC_BTN_APPLY, g_hInst, NULL);
        CreateWindow("BUTTON", "Settings...", WS_CHILD | WS_VISIBLE,
                     240, 34, 52, 22, hWnd, (HMENU)IDC_BTN_SETTINGS, g_hInst, NULL);
        g_hStatus = CreateWindow("STATIC", "", WS_CHILD | WS_VISIBLE,
                                 8, 38, 224, 18, hWnd, (HMENU)IDC_LBL_STATUS, g_hInst, NULL);
        refresh_state();
        populate_mode_combo();
        update_ui();
        rebuild_menus(hWnd);
        return 0;

    case WM_MEASUREITEM:
        if (wParam != IDC_MODE_LIST) break;
        ((MEASUREITEMSTRUCT FAR *)lParam)->itemHeight = GetSystemMetrics(SM_CYMENU);
        return TRUE;

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT FAR *item = (DRAWITEMSTRUCT FAR *)lParam;
        char text[64];
        int selected, color;
        if (wParam != IDC_MODE_LIST) break;
        if (item->itemID == (UINT)-1) return TRUE;
        selected = (item->itemState & ODS_SELECTED) && selectable((s2l_u8)(item->itemID - 1));
        color = selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT;
        if (!selectable((s2l_u8)(item->itemID - 1))) color = COLOR_GRAYTEXT;
        SendMessage(item->hwndItem, CB_GETLBTEXT, item->itemID, (LPARAM)(LPSTR)text);
        SetTextColor(item->hDC, GetSysColor(color));
        SetBkColor(item->hDC, GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
        ExtTextOut(item->hDC, item->rcItem.left + 2, item->rcItem.top, ETO_OPAQUE | ETO_CLIPPED,
                   &item->rcItem, text, lstrlen(text), NULL);
        return TRUE;
    }

    case WM_ACTIVATE:
        if (wParam && g_hList) {
            rebuild_menus(hWnd);
            update_ui();
        }
        break;

    case WM_COMMAND:
        if (wParam == IDC_MODE_LIST && HIWORD(lParam) == CBN_SELCHANGE) {
            int sel = (int)SendMessage(g_hList, CB_GETCURSEL, 0, 0L);
            EnableWindow(GetDlgItem(hWnd, IDC_BTN_APPLY), selectable((s2l_u8)(sel - 1)));
            return 0;
        }
        if (wParam == IDC_MODE_LIST && HIWORD(lParam) == CBN_SELENDOK) {
            int sel = (int)SendMessage(g_hList, CB_GETCURSEL, 0, 0L);
            if (!selectable((s2l_u8)(sel - 1))) update_ui();
            return 0;
        }
        if (wParam == IDC_BTN_APPLY) {
            int sel = (int)SendMessage(g_hList, CB_GETCURSEL, 0, 0L);
            apply_mode((sel <= 0) ? SND2LPT_DEV_OFF : (s2l_u8)(sel - 1));
            rebuild_menus(hWnd);
            return 0;
        }
        if (wParam == IDC_BTN_SETTINGS || wParam == IDM_SETTINGS) {
            open_settings();
            rebuild_menus(hWnd);
            return 0;
        }
        if (wParam == IDM_MODE_OFF) {
            apply_mode(SND2LPT_DEV_OFF);
            rebuild_menus(hWnd);
            return 0;
        }
        if (wParam >= IDM_MODE_BASE && wParam < IDM_MODE_BASE + SND2LPT_DEV_COUNT) {
            apply_mode((s2l_u8)(wParam - IDM_MODE_BASE));
            rebuild_menus(hWnd);
            return 0;
        }
        if (wParam == IDM_AUTO_MIDI) {
            g_drv_cfg.flags ^= SND2LPT_FLAG_AUTO_MIDI;
            snd2lpt_ini_save(&g_drv_cfg);
            if (vxd16_is_connected()) vxd16_set_config(&g_drv_cfg, &g_st);
            rebuild_menus(hWnd);
            return 0;
        }
        if (wParam == IDM_AUTO_WAVE) {
            g_drv_cfg.flags ^= SND2LPT_FLAG_AUTO_WAVE;
            snd2lpt_ini_save(&g_drv_cfg);
            if (vxd16_is_connected()) vxd16_set_config(&g_drv_cfg, &g_st);
            rebuild_menus(hWnd);
            return 0;
        }
        if (wParam >= IDM_MIDI_BASE && wParam < IDM_MIDI_BASE + 16) {
            MessageBox(hWnd,
                "In Windows 3.1, open Control Panel -> MIDI Mapper to choose the active MIDI output device.",
                "SND2LPT", MB_ICONINFORMATION | MB_OK);
            WinExec("CONTROL.EXE", SW_SHOW);
            return 0;
        }
        if (wParam >= IDM_WAVE_BASE && wParam < IDM_WAVE_BASE + 16) {
            MessageBox(hWnd,
                "In Windows 3.1, open Control Panel -> Drivers to order Wave output drivers.",
                "SND2LPT", MB_ICONINFORMATION | MB_OK);
            WinExec("CONTROL.EXE", SW_SHOW);
            return 0;
        }
        if (wParam == IDM_OPEN_CTRL) {
            WinExec("CONTROL.EXE", SW_SHOW);
            return 0;
        }
        if (wParam == IDM_STATUS) {
            char msg[192];
            refresh_state();
            wsprintf(msg,
                "VxD: %s\nActive: %s\nLPT: 0x%X\nTrapped: 0x%X (%u)\nConflict: 0x%X",
                vxd16_is_connected() ? (LPSTR)"Connected" : (LPSTR)"Not loaded",
                (LPSTR)snd2lpt_dev_name(g_drv_cfg.active_mode),
                g_drv_cfg.lpt_port,
                g_st.trapped_base, g_st.trapped_count, g_st.conflict_port);
            snd2lpt_show_status(g_hInst, hWnd, msg);
            rebuild_menus(hWnd);
            update_ui();
            return 0;
        }
        if (wParam == IDM_EXIT) {
            DestroyWindow(hWnd);
            return 0;
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

int PASCAL WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    WNDCLASS wc;
    MSG msg;
    (void)lpCmd;

    g_hInst = hInst;
    if (!hPrev) {
        s2l_memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc   = MainWndProc16;
        wc.hInstance     = hInst;
        wc.hIcon         = LoadIcon(hInst, MAKEINTRESOURCE(IDI_SND2LPT));
        wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = APP_CLASS;
        if (!RegisterClass(&wc)) {
            return 1;
        }
    }

    g_hWnd = CreateWindow(APP_CLASS, "SND2LPT",
                          WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                          CW_USEDEFAULT, CW_USEDEFAULT, 308, 108,
                          NULL, NULL, hInst, NULL);
    if (!g_hWnd) {
        return 1;
    }

    ShowWindow(g_hWnd, nShow);
    UpdateWindow(g_hWnd);

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#include "../common/snd2lpt_proto.h"
#include "../common/snd2lpt_core.h"
#include "../common/ini_cfg.h"
#include "../common/cfg_dlg.h"
#include "../common/cfg_res.h"
#include "../common/status.h"
#include "../../common/voxf.h"
#include "firmware.h"

#define IDI_SND2LPT      1
#define WM_TRAYICON      (WM_USER + 1)
#define TRAY_ICON_ID     1

#define IDM_MODE_OFF     1000
#define IDM_MODE_BASE    1010
#define IDM_AUTO_MIDI    1030
#define IDM_AUTO_WAVE    1031
#define IDM_SETTINGS     1040
#define IDM_STATUS       1041
#define IDM_EXIT         1042
#define IDM_FIRMWARE     1043
#define IDM_MIDI_BASE    2000 /* 2000..2031 */
#define IDM_WAVE_BASE    2100 /* 2100..2131 */

static const char APP_CLASS[] = "SND2LPT_Tray_Class";
static const char REG_MIDIMAP[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Multimedia\\MIDIMap";
static const char REG_WAVEMAP[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Multimedia\\Sound Mapper";

static HINSTANCE        g_hInst;
static HWND             g_hWnd;
static HICON            g_hIcon;
static HANDLE           g_hVxD = INVALID_HANDLE_VALUE;
static DWORD            g_vxd_err = 0;
static snd2lpt_config_t g_cfg;
static snd2lpt_status_t g_st;

static HANDLE try_open_vxd(const char *path, DWORD flags) {
    HANDLE h = CreateFileA(path, 0, 0, NULL, 0, flags, NULL);
    g_vxd_err = (h == INVALID_HANDLE_VALUE) ? GetLastError() : 0;
    return h;
}

static HANDLE open_vxd(void) {
    char sysdir[MAX_PATH];
    char path[MAX_PATH + 32];
    DWORD n;
    HANDLE h;

    g_vxd_err = 0;

    /* 1. Already-loaded static or dynamic VxD by DDB name. */
    h = try_open_vxd("\\\\.\\SND2LPT", 0);
    if (h != INVALID_HANDLE_VALUE) {
        return h;
    }

    /* 2. Dynamic load from WINDOWS\SYSTEM or search path. */
    h = try_open_vxd("\\\\.\\SND2LPT.VXD", FILE_FLAG_DELETE_ON_CLOSE);
    if (h != INVALID_HANDLE_VALUE) {
        return h;
    }

    /* 3. Dynamic load by explicit system directory path. */
    n = GetSystemDirectoryA(sysdir, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        wsprintfA(path, "\\\\.\\%s\\SND2LPT.VXD", sysdir);
        h = try_open_vxd(path, FILE_FLAG_DELETE_ON_CLOSE);
        if (h != INVALID_HANDLE_VALUE) {
            return h;
        }
    }

    /* 4. Dynamic load from the directory containing SND2TRAY.EXE. */
    n = GetModuleFileNameA(NULL, path + 4, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        char *slash = NULL;
        DWORD i;
        path[0] = '\\';
        path[1] = '\\';
        path[2] = '.';
        path[3] = '\\';
        for (i = 4; path[i]; i++) {
            if (path[i] == '\\' || path[i] == '/') {
                slash = &path[i];
            }
        }
        if (slash) {
            lstrcpyA(slash + 1, "SND2LPT.VXD");
            h = try_open_vxd(path, FILE_FLAG_DELETE_ON_CLOSE);
            if (h != INVALID_HANDLE_VALUE) {
                return h;
            }
        }
    }

    return INVALID_HANDLE_VALUE;
}

static BOOL vxd_ioctl(DWORD fn, const void *in_buf, DWORD in_len,
                      void *out_buf, DWORD out_len, DWORD *ret_len) {
    DWORD dummy = 0;
    if (g_hVxD == INVALID_HANDLE_VALUE) {
        g_hVxD = open_vxd();
        if (g_hVxD == INVALID_HANDLE_VALUE) {
            return FALSE;
        }
    }
    return DeviceIoControl(g_hVxD, SND2LPT_IOCTL_BASE | fn,
                           (LPVOID)in_buf, in_len, out_buf, out_len,
                           ret_len ? ret_len : &dummy, NULL);
}

BOOL snd2lpt_test_pins(BOOL start, snd2lpt_pins_t *pins) {
    DWORD got = 0;
    return vxd_ioctl(SND2LPT_FN_PINS, &start, start ? 1 : 0, pins, sizeof(*pins), &got) &&
           got == sizeof(*pins);
}

int voxf_exchange(const VoxPacket *packet, VoxReply *reply) {
    DWORD got = 0;
    return vxd_ioctl(SND2LPT_FN_FLASH, packet, sizeof(*packet), reply, sizeof(*reply), &got) &&
           got == sizeof(*reply);
}

static void refresh_state(void) {
    DWORD ret = 0;
    if (vxd_ioctl(SND2LPT_FN_GET_STATUS, NULL, 0, &g_st, sizeof(g_st), &ret) &&
        ret >= sizeof(g_st) && g_st.version == SND2LPT_PROTO_VER) {
        g_cfg = g_st.config;
    } else {
        s2l_memset(&g_st, 0, sizeof(g_st));
        snd2lpt_ini_load(&g_cfg);
        g_st.active_mode = g_cfg.active_mode = SND2LPT_DEV_OFF;
        g_st.config      = g_cfg;
    }
}

static void update_tooltip(BOOL add) {
    NOTIFYICONDATAA nid;
    char hex[8];
    s2l_u16 p;

    s2l_memset(&nid, 0, sizeof(nid));
    nid.cbSize           = sizeof(nid);
    nid.hWnd             = g_hWnd;
    nid.uID              = TRAY_ICON_ID;
    nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon            = g_hIcon;

    lstrcpyA(nid.szTip, "SND2LPT: ");
    lstrcatA(nid.szTip, snd2lpt_dev_short_name(g_cfg.active_mode));
    p = snd2lpt_mode_port(&g_cfg, g_cfg.active_mode);
    if (p) {
        lstrcatA(nid.szTip, " (");
        snd2lpt_fmt_hex16(hex, p);
        lstrcatA(nid.szTip, hex);
        lstrcatA(nid.szTip, ")");
    }
    lstrcatA(nid.szTip, " LPT ");
    snd2lpt_fmt_hex16(hex, g_cfg.lpt_port);
    lstrcatA(nid.szTip, hex);
    if (g_st.conflict_port) {
        lstrcatA(nid.szTip, " [CONFLICT]");
    }
    if (g_hVxD == INVALID_HANDLE_VALUE) {
        lstrcatA(nid.szTip, " [No VxD]");
    } else if (!g_st.supported_mask) {
        lstrcatA(nid.szTip, " [No modes]");
    }

    Shell_NotifyIconA(add ? NIM_ADD : NIM_MODIFY, &nid);
}

static void remove_tray_icon(void) {
    NOTIFYICONDATAA nid;
    s2l_memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd   = g_hWnd;
    nid.uID    = TRAY_ICON_ID;
    Shell_NotifyIconA(NIM_DELETE, &nid);
}

/* ---------------- Windows MIDI / Wave Mapper switching ---------------- */

static BOOL get_reg_string(const char *subkey, const char *valname, char *out, DWORD out_sz) {
    HKEY hk = NULL;
    DWORD type = 0;
    DWORD sz = out_sz;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, subkey, 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        out[0] = '\0';
        return FALSE;
    }
    if (RegQueryValueExA(hk, valname, NULL, &type, (LPBYTE)out, &sz) != ERROR_SUCCESS ||
        type != REG_SZ) {
        out[0] = '\0';
        RegCloseKey(hk);
        return FALSE;
    }
    RegCloseKey(hk);
    return TRUE;
}

static void set_win_midi_out(UINT dev_id) {
    MIDIOUTCAPSA caps;
    HKEY hk = NULL;
    DWORD disp = 0;
    DWORD zero = 0;
    DWORD cnt = 0;
    DWORD sz = sizeof(cnt);
    DWORD res = 0;

    if (midiOutGetDevCapsA(dev_id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
        return;
    }
    if (RegCreateKeyExA(HKEY_CURRENT_USER, REG_MIDIMAP, 0, NULL, 0,
                        KEY_READ | KEY_WRITE, NULL, &hk, &disp) == ERROR_SUCCESS) {
        RegSetValueExA(hk, "CurrentInstrument", 0, REG_SZ,
                       (const BYTE *)caps.szPname, (DWORD)lstrlenA(caps.szPname) + 1);
        RegSetValueExA(hk, "UseScheme", 0, REG_DWORD, (const BYTE *)&zero, sizeof(zero));
        RegSetValueExA(hk, "AutoScheme", 0, REG_DWORD, (const BYTE *)&zero, sizeof(zero));
        RegQueryValueExA(hk, "ConfigureCount", NULL, NULL, (LPBYTE)&cnt, &sz);
        cnt++;
        RegSetValueExA(hk, "ConfigureCount", 0, REG_DWORD, (const BYTE *)&cnt, sizeof(cnt));
        RegCloseKey(hk);
        SendMessageTimeoutA(HWND_BROADCAST, WM_WININICHANGE, 0, (LPARAM)"MIDIMap",
                            SMTO_ABORTIFHUNG, 500, &res);
    }
}

static void set_win_wave_out(UINT dev_id) {
    WAVEOUTCAPSA caps;
    HKEY hk = NULL;
    DWORD disp = 0;
    DWORD zero = 0;
    DWORD res = 0;

    if (waveOutGetDevCapsA(dev_id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
        return;
    }
    if (RegCreateKeyExA(HKEY_CURRENT_USER, REG_WAVEMAP, 0, NULL, 0,
                        KEY_WRITE, NULL, &hk, &disp) == ERROR_SUCCESS) {
        RegSetValueExA(hk, "Playback", 0, REG_SZ,
                       (const BYTE *)caps.szPname, (DWORD)lstrlenA(caps.szPname) + 1);
        RegSetValueExA(hk, "PreferredOnly", 0, REG_DWORD, (const BYTE *)&zero, sizeof(zero));
        RegCloseKey(hk);
        SendMessageTimeoutA(HWND_BROADCAST, WM_WININICHANGE, 0, (LPARAM)"Sound Mapper",
                            SMTO_ABORTIFHUNG, 500, &res);
    }
}

static void show_conflict_if_any(HWND owner) {
    if (g_st.conflict_port) {
        char buf[128];
        char hex[8];
        snd2lpt_fmt_hex16(hex, g_st.conflict_port);
        wsprintfA(buf,
            "Another driver owns I/O port 0x%s.\n"
            "Open Settings to choose a different port, or select Off (Real Hardware).",
            hex);
        MessageBoxA(owner, buf, "SND2LPT Port Conflict", MB_ICONEXCLAMATION | MB_OK);
    }
}

/* ---------------- Settings dialog ---------------- */

static BOOL CALLBACK SettingsDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_INITDIALOG:
        refresh_state();
        snd2lpt_dlg_init_combos(hDlg);
        snd2lpt_dlg_load(hDlg, &g_cfg, g_st.supported_mask);

        if (g_hVxD == INVALID_HANDLE_VALUE) {
            SetDlgItemTextA(hDlg, IDC_STATUS_TEXT, "SND2LPT.VXD not loaded");
        } else if (!g_st.supported_mask) {
            SetDlgItemTextA(hDlg, IDC_STATUS_TEXT, "No modes available. Check LPT and firmware.");
        } else if (g_st.conflict_port) {
            char buf[64];
            wsprintfA(buf, "Conflict at port 0x%X", g_st.conflict_port);
            SetDlgItemTextA(hDlg, IDC_STATUS_TEXT, buf);
        } else {
            char buf[64];
            wsprintfA(buf, "VxD active (VMM %u.%02u)",
                      g_st.vmm_version >> 8, g_st.vmm_version & 0xFF);
            SetDlgItemTextA(hDlg, IDC_STATUS_TEXT, buf);
        }
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            DWORD ret = 0;
            snd2lpt_dlg_save(hDlg, &g_cfg);
            vxd_ioctl(SND2LPT_FN_SET_CONFIG, &g_cfg, sizeof(g_cfg), &g_st, sizeof(g_st), &ret);
            refresh_state();
            snd2lpt_ini_save(&g_cfg);
            update_tooltip(FALSE);
            show_conflict_if_any(hDlg);
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* ---------------- Popup menu ---------------- */

static void show_tray_menu(HWND hWnd) {
    HMENU hMenu = CreatePopupMenu();
    HMENU hMidi = CreatePopupMenu();
    HMENU hWave = CreatePopupMenu();
    POINT pt;
    UINT  i;
    UINT  n_midi;
    UINT  n_wave;
    char  cur_name[128];
    char  label[96];
    char  hex[8];
    DWORD cmd;
    s2l_u16 available;

    refresh_state();
    available = g_cfg.enabled_mask & g_st.supported_mask;

    AppendMenuA(hMenu, MF_STRING | ((g_cfg.active_mode == SND2LPT_DEV_OFF) ? MF_CHECKED : 0),
                IDM_MODE_OFF, "Off (Real Hardware)");
    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);

    for (i = 0; i < SND2LPT_DEV_COUNT; i++) {
        UINT flags = MF_STRING;
        s2l_u16 p = snd2lpt_mode_port(&g_cfg, (s2l_u8)i);
        if (!(available & (1u << i))) {
            flags |= MF_GRAYED;
        } else if (g_cfg.active_mode == i) {
            flags |= MF_CHECKED;
        }
        if (p) {
            snd2lpt_fmt_hex16(hex, p);
            wsprintfA(label, "%u: %s (0x%s)", i, snd2lpt_dev_name((s2l_u8)i), hex);
        } else {
            wsprintfA(label, "%u: %s", i, snd2lpt_dev_name((s2l_u8)i));
        }
        AppendMenuA(hMenu, flags, IDM_MODE_BASE + i, label);
    }

    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);

    /* Windows MIDI Output submenu (switch between SND2LPT and real MIDI). */
    get_reg_string(REG_MIDIMAP, "CurrentInstrument", cur_name, sizeof(cur_name));
    n_midi = midiOutGetNumDevs();
    if (n_midi > 32) n_midi = 32;
    if (n_midi == 0) {
        AppendMenuA(hMidi, MF_STRING | MF_GRAYED, 0, "(No MIDI devices)");
    } else {
        for (i = 0; i < n_midi; i++) {
            MIDIOUTCAPSA caps;
            if (midiOutGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                UINT fl = MF_STRING;
                if (!(available & SND2LPT_MIDI_MASK) && !lstrcmpiA(caps.szPname, "SND2LPT General MIDI")) fl |= MF_GRAYED;
                if (lstrcmpiA(cur_name, caps.szPname) == 0) {
                    fl |= MF_CHECKED;
                }
                AppendMenuA(hMidi, fl, IDM_MIDI_BASE + i, caps.szPname);
            }
        }
    }
    AppendMenuA(hMenu, MF_POPUP, (UINT_PTR)hMidi, "Windows MIDI Output");

    /* Windows Wave Output submenu. */
    get_reg_string(REG_WAVEMAP, "Playback", cur_name, sizeof(cur_name));
    n_wave = waveOutGetNumDevs();
    if (n_wave > 32) n_wave = 32;
    if (n_wave == 0) {
        AppendMenuA(hWave, MF_STRING | MF_GRAYED, 0, "(No Wave devices)");
    } else {
        for (i = 0; i < n_wave; i++) {
            WAVEOUTCAPSA caps;
            if (waveOutGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
                UINT fl = MF_STRING;
                if (!(available & SND2LPT_WAVE_MASK) && !lstrcmpiA(caps.szPname, "SND2LPT Wave DAC")) fl |= MF_GRAYED;
                if (lstrcmpiA(cur_name, caps.szPname) == 0) {
                    fl |= MF_CHECKED;
                }
                AppendMenuA(hWave, fl, IDM_WAVE_BASE + i, caps.szPname);
            }
        }
    }
    AppendMenuA(hMenu, MF_POPUP, (UINT_PTR)hWave, "Windows Wave Output");

    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hMenu, MF_STRING | ((available & SND2LPT_MIDI_MASK) ? 0 : MF_GRAYED) |
                ((g_cfg.flags & SND2LPT_FLAG_AUTO_MIDI) ? MF_CHECKED : 0),
                IDM_AUTO_MIDI, "Auto-switch to MIDI on playback");
    AppendMenuA(hMenu, MF_STRING | ((available & SND2LPT_WAVE_MASK) ? 0 : MF_GRAYED) |
                ((g_cfg.flags & SND2LPT_FLAG_AUTO_WAVE) ? MF_CHECKED : 0),
                IDM_AUTO_WAVE, "Auto-switch to Wave DAC on playback");
    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hMenu, MF_STRING, IDM_SETTINGS, "Settings...");
    AppendMenuA(hMenu, MF_STRING, IDM_STATUS, "Status / Test pins...");
    AppendMenuA(hMenu, MF_STRING, IDM_FIRMWARE, "Update firmware...");
    AppendMenuA(hMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hMenu, MF_STRING, IDM_EXIT, "Exit");

    GetCursorPos(&pt);
    SetForegroundWindow(hWnd);
    cmd = (DWORD)TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, NULL);
    PostMessageA(hWnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);

    if (cmd == IDM_MODE_OFF || (cmd >= IDM_MODE_BASE && cmd < IDM_MODE_BASE + SND2LPT_DEV_COUNT)) {
        s2l_u8 m = cmd == IDM_MODE_OFF ? SND2LPT_DEV_OFF : (s2l_u8)(cmd - IDM_MODE_BASE);
        vxd_ioctl(SND2LPT_FN_SET_MODE, &m, 1, &g_st, sizeof(g_st), NULL);
        refresh_state();
        if (g_cfg.active_mode == m) snd2lpt_ini_save(&g_cfg);
        update_tooltip(FALSE);
        show_conflict_if_any(hWnd);
    } else if (cmd >= IDM_MIDI_BASE && cmd < IDM_MIDI_BASE + 32) {
        set_win_midi_out((UINT)(cmd - IDM_MIDI_BASE));
    } else if (cmd >= IDM_WAVE_BASE && cmd < IDM_WAVE_BASE + 32) {
        set_win_wave_out((UINT)(cmd - IDM_WAVE_BASE));
    } else if (cmd == IDM_AUTO_MIDI) {
        g_cfg.flags ^= SND2LPT_FLAG_AUTO_MIDI;
        snd2lpt_ini_save(&g_cfg);
        vxd_ioctl(SND2LPT_FN_SET_CONFIG, &g_cfg, sizeof(g_cfg), &g_st, sizeof(g_st), NULL);
    } else if (cmd == IDM_AUTO_WAVE) {
        g_cfg.flags ^= SND2LPT_FLAG_AUTO_WAVE;
        snd2lpt_ini_save(&g_cfg);
        vxd_ioctl(SND2LPT_FN_SET_CONFIG, &g_cfg, sizeof(g_cfg), &g_st, sizeof(g_st), NULL);
    } else if (cmd == IDM_SETTINGS) {
        DialogBoxA(g_hInst, MAKEINTRESOURCEA(IDD_SETTINGS), hWnd, SettingsDlgProc);
    } else if (cmd == IDM_FIRMWARE) {
        if (g_hVxD == INVALID_HANDLE_VALUE) {
            MessageBoxA(hWnd, "Install the matching SND2LPT.VXD driver first.", "SND2LPT", MB_ICONERROR);
            return;
        }
        update_firmware(g_hInst, hWnd, g_cfg.lpt_port);
        refresh_state();
        update_tooltip(FALSE);
    } else if (cmd == IDM_STATUS) {
        char msg[320];
        char vxd_str[128];
        refresh_state();
        if (g_hVxD != INVALID_HANDLE_VALUE) {
            lstrcpyA(vxd_str, g_st.supported_mask ? "Connected" : "No modes. Check LPT and firmware.");
        } else {
            wsprintfA(vxd_str, "Not loaded (error %lu)", (unsigned long)g_vxd_err);
        }
        wsprintfA(msg,
            "VxD: %s\nVMM version: %u.%02u\nActive mode: %s\nLPT port: 0x%X\n"
            "Trapped ports: 0x%X (%u ports)\nConflict port: 0x%X\nWave DSS fallback: %s",
            vxd_str,
            g_st.vmm_version >> 8, g_st.vmm_version & 0xFF,
            snd2lpt_dev_name(g_cfg.active_mode),
            g_cfg.lpt_port,
            g_st.trapped_base, g_st.trapped_count,
            g_st.conflict_port,
            g_st.wave_using_dss ? "Yes" : "No");
        snd2lpt_show_status(g_hInst, hWnd, msg);
        refresh_state();
        update_tooltip(FALSE);
    } else if (cmd == IDM_EXIT) {
        DestroyWindow(hWnd);
    }
}

static LRESULT CALLBACK TrayWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TRAYICON:
        if (IsWindowEnabled(hWnd) && (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP)) {
            show_tray_menu(hWnd);
        }
        return 0;

    case WM_DESTROY:
        remove_tray_icon();
        if (g_hVxD != INVALID_HANDLE_VALUE) {
            CloseHandle(g_hVxD);
            g_hVxD = INVALID_HANDLE_VALUE;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    WNDCLASSA wc;
    MSG msg;
    (void)hPrev;
    (void)lpCmd;
    (void)nShow;

    if (FindWindowA(APP_CLASS, NULL) != NULL) {
        return 0;
    }

    g_hInst = hInst;
    g_hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(IDI_SND2LPT));
    if (!g_hIcon) {
        g_hIcon = LoadIconA(NULL, IDI_APPLICATION);
    }

    s2l_memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = TrayWndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = APP_CLASS;
    if (!RegisterClassA(&wc)) {
        return 1;
    }

    g_hWnd = CreateWindowA(APP_CLASS, "SND2LPT", WS_OVERLAPPED,
                           0, 0, 0, 0, NULL, NULL, hInst, NULL);
    if (!g_hWnd) {
        return 1;
    }

    g_hVxD = open_vxd();
    refresh_state();
    update_tooltip(TRUE);

    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}

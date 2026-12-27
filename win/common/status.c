/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "status.h"
#include "cfg_res.h"

static const int inputs[] = {2,3,4,5,6,7,8,9,1,14,16,17};
static const char *names[] = {"D0","D1","D2","D3","D4","D5","D6","D7","STROBE","AUTOFEED","INIT","SELIN"};

static void pin_numbers(char *text, s2l_u16 mask) {
    int i;
    text[0] = 0;
    for (i = 0; i < 12; ++i) {
        if (mask & (1u << i)) wsprintf(text + lstrlen(text), " %d", inputs[i]);
    }
    if (!mask) lstrcpy(text, " none");
}

static void show_pins(HWND dlg, const snd2lpt_pins_t *test) {
    static const int outputs[] = {10,11,12,13,15};
    static const char *signals[] = {"ACK","BUSY","PE","SELECT","ERROR"};
    int i, errors = 0;
    char line[128], high[40], low[40];
    if (!test->paths) {
        SetDlgItemText(dlg, IDC_PIN_RESULT, "No echo. Check LPT, power, firmware and the control wires.");
        return;
    }
    for (i = 0; i < 26; ++i) {
        if (test->sample[i] == 0xFFFFu) {
            SetDlgItemText(dlg, IDC_PIN_RESULT, "Lost the echo during the test. Check the cable and retry.");
            return;
        }
    }
    for (i = 0; i < 12; ++i) {
        unsigned bit = 1u << i;
        s2l_u16 up = test->sample[2 + i * 2] ^ test->sample[0];
        s2l_u16 down = test->sample[3 + i * 2] ^ test->sample[1];
        char *result = line + wsprintf(line, "%02d  %-9s  ", inputs[i], (LPCSTR)names[i]);
        if (!(test->sample[0] & bit) && (test->sample[1] & bit) && up == bit && down == bit) {
            lstrcpy(result, "OK");
        } else {
            ++errors;
            if (test->sample[0] & bit) lstrcpy(result, "HIGH when driven LOW");
            else if (!(test->sample[1] & bit)) lstrcpy(result, "LOW when driven HIGH");
            else {
                pin_numbers(high, up);
                pin_numbers(low, down);
                wsprintf(result, "HIGH ->%s   LOW ->%s", (LPCSTR)high, (LPCSTR)low);
            }
        }
        SendDlgItemMessage(dlg, IDC_PIN_LIST, LB_ADDSTRING, 0, (LPARAM)(LPSTR)line);
    }
    for (i = 0; i < test->paths; ++i) {
        int expected = (test->paths == 3 && i == 2) ? 11 : outputs[i];
        char *result = line + wsprintf(line, "%02d  %-9s  ", outputs[i], (LPCSTR)signals[i]);
        if (test->source[i] == expected) lstrcpy(result, "OK");
        else {
            ++errors;
            if (test->source[i]) wsprintf(result, "Signal from pin %d", test->source[i]);
            else lstrcpy(result, "Missing or inconsistent echo");
        }
        SendDlgItemMessage(dlg, IDC_PIN_LIST, LB_ADDSTRING, 0, (LPARAM)(LPSTR)line);
    }
    wsprintf(line, "%s - 12 inputs, %u return line%s, %d error%s.", (LPCSTR)(errors ? "FAIL" : "PASS"),
             test->paths, (LPCSTR)(test->paths == 1 ? "" : "s"), errors, (LPCSTR)(errors == 1 ? "" : "s"));
    if (test->paths == 3) lstrcat(line, " BUSY and PE share one output.");
    SetDlgItemText(dlg, IDC_PIN_RESULT, line);
}

static BOOL CALLBACK status_proc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    snd2lpt_pins_t pins;
    switch (msg) {
    case WM_INITDIALOG:
        SetDlgItemText(dlg, IDC_STATUS_TEXT, (LPCSTR)lParam);
        SendDlgItemMessage(dlg, IDC_PIN_LIST, WM_SETFONT, (WPARAM)GetStockObject(ANSI_FIXED_FONT), 0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        if (LOWORD(wParam) != IDC_PIN_TEST) return FALSE;
        SendDlgItemMessage(dlg, IDC_PIN_LIST, LB_RESETCONTENT, 0, 0);
        if (!snd2lpt_test_pins(TRUE, &pins)) {
            SetDlgItemText(dlg, IDC_PIN_RESULT, "Cannot start. Close audio programs and check the VxD.");
        } else if (SetTimer(dlg, 1, 100, NULL)) {
            EnableWindow(GetDlgItem(dlg, IDC_PIN_TEST), FALSE);
            SetDlgItemText(dlg, IDC_PIN_RESULT, "Testing DB25 pins...");
        } else SetDlgItemText(dlg, IDC_PIN_RESULT, "No Windows timer available. Retry after the test finishes.");
        return TRUE;
    case WM_TIMER:
        if (!snd2lpt_test_pins(FALSE, &pins)) SetDlgItemText(dlg, IDC_PIN_RESULT, "Cannot read the VxD.");
        else if (pins.phase) return TRUE;
        else show_pins(dlg, &pins);
        KillTimer(dlg, 1);
        EnableWindow(GetDlgItem(dlg, IDC_PIN_TEST), TRUE);
        return TRUE;
    }
    return FALSE;
}

void snd2lpt_show_status(HINSTANCE instance, HWND owner, LPCSTR status) {
    DLGPROC proc = MakeProcInstance((DLGPROC)status_proc, instance);
    DialogBoxParam(instance, MAKEINTRESOURCE(IDD_STATUS), owner, proc, (LPARAM)status);
    FreeProcInstance(proc);
}

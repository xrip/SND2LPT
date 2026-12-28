/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <windows.h>
#include <commdlg.h>
#include "../../common/voxf.h"
#include "firmware.h"

#define WM_FLASH_PROGRESS (WM_USER + 20)
#define WM_FLASH_DONE     (WM_USER + 21)

static HANDLE image_file;
static HWND progress_window;
static const char *result;

int voxf_rewind(void) {
    return SetFilePointer(image_file, 0, NULL, FILE_BEGIN) == 0;
}

int voxf_read(void *data, uint16_t count) {
    DWORD got;
    return ReadFile(image_file, data, count, &got, NULL) && got == count;
}

void voxf_delay(void) {
    Sleep(110);
}

void voxf_progress(uint8_t chip, uint16_t page, uint16_t total) {
    PostMessageA(progress_window, WM_FLASH_PROGRESS, chip, MAKELPARAM(page, total));
}

static DWORD WINAPI transfer(LPVOID arg) {
    DWORD high, size;
    (void)arg;
    size = GetFileSize(image_file, &high);
    result = size == INVALID_FILE_SIZE || high ? "Cannot read the image size." : voxf_flash(size);
    if (!result) Sleep(350); /* Wait for the board before the tray reads the mode list. */
    PostMessageA(progress_window, WM_FLASH_DONE, 0, 0);
    return 0;
}

static BOOL CALLBACK progress_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG: {
        DWORD id;
        HANDLE thread;
        progress_window = window;
        result = "Cannot start the firmware update.";
        thread = CreateThread(NULL, 0, transfer, NULL, 0, &id);
        if (thread) CloseHandle(thread);
        else EndDialog(window, IDCANCEL);
        return TRUE;
    }
    case WM_FLASH_PROGRESS: {
        unsigned total = HIWORD(lp), page = LOWORD(lp);
        const char *chip = wp == VOXF_CH32 ? "CH32V003" : wp == VOXF_PY32 ? "PY32F003" : "RP2040";
        char line[96];
        if (page == total)
            lstrcpyA(line, "Waiting for the board to finish writing...");
        else
            wsprintfA(line, "%s  -  %s  -  %u%%", chip, total > 512 ? "Program and bank" : "Program",
                      100u * page / total);
        SetDlgItemTextA(window, IDC_FIRMWARE_STATUS, line);
        return TRUE;
    }
    case WM_FLASH_DONE:
        EndDialog(window, IDOK);
        return TRUE;
    case WM_CLOSE:
    case WM_COMMAND:
        return TRUE;
    }
    return FALSE;
}

void update_firmware(HINSTANCE instance, HWND owner, unsigned port) {
    OPENFILENAMEA pick;
    char file[MAX_PATH] = "";
    char question[MAX_PATH + 300];

    ZeroMemory(&pick, sizeof(pick));
#ifdef OPENFILENAME_SIZE_VERSION_400A
    pick.lStructSize = OPENFILENAME_SIZE_VERSION_400A;
#else
    pick.lStructSize = sizeof(pick);
#endif
    pick.hwndOwner = owner;
    pick.lpstrTitle = "Select SND2LPT firmware";
    pick.lpstrFilter = "SND2LPT firmware (*.uf2, *.bin)\0*.uf2;*.bin\0"
                       "RP2040 full image (*.uf2)\0*.uf2\0Application update (*.bin)\0*.bin\0";
    pick.lpstrFile = file;
    pick.nMaxFile = sizeof(file);
    pick.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameA(&pick)) return;

    wsprintfA(question, "Install this image through LPT 0x%X?\n\n%s\n\n"
              "Use UF2 to install or change RP2040 banks. BIN updates only the program.\n"
              "CH32 requires the VOXF loader.\n\n"
              "Stop audio playback. Keep the board connected and powered until the update finishes.",
              port, file);
    if (MessageBoxA(owner, question, "SND2LPT Firmware Update",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    image_file = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                             FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (image_file == INVALID_HANDLE_VALUE) {
        MessageBoxA(owner, "Cannot open the firmware file.", "SND2LPT", MB_ICONERROR);
        return;
    }
    if (DialogBoxA(instance, MAKEINTRESOURCEA(IDD_FIRMWARE), owner, progress_proc) == -1)
        result = "Cannot open the update window.";
    CloseHandle(image_file);
    MessageBoxA(owner, result ? result : "Update complete. Select a sound mode in the tray menu.",
                "SND2LPT Firmware Update", result ? MB_ICONERROR : MB_ICONINFORMATION);
}

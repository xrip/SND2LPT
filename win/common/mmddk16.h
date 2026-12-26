/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_MMDDK16_H
#define SND2LPT_MMDDK16_H

#include <windows.h>
#include <mmsystem.h>

/* Driver messages (Win16 SDK / DDK). */
#ifndef DRV_LOAD
#define DRV_LOAD            0x0001
#define DRV_ENABLE          0x0002
#define DRV_OPEN            0x0003
#define DRV_CLOSE           0x0004
#define DRV_DISABLE         0x0005
#define DRV_FREE            0x0006
#define DRV_CONFIGURE       0x0007
#define DRV_QUERYCONFIGURE  0x0008
#define DRV_INSTALL         0x0009
#define DRV_REMOVE          0x000A
#endif

#ifndef DRVCNF_CANCEL
#define DRVCNF_CANCEL       0x0000
#define DRVCNF_OK           0x0001
#define DRVCNF_RESTART      0x0002
#endif

/* MIDI output driver messages. */
#define MODM_GETNUMDEVS     1
#define MODM_GETDEVCAPS     2
#define MODM_OPEN           3
#define MODM_CLOSE          4
#define MODM_DATA           5
#define MODM_LONGDATA       6
#define MODM_RESET          7

/* Wave output driver messages. */
#define WODM_GETNUMDEVS     1
#define WODM_GETDEVCAPS     2
#define WODM_OPEN           3
#define WODM_CLOSE          4
#define WODM_WRITE          7
#define WODM_PAUSE          8
#define WODM_RESTART        9
#define WODM_RESET          10
#define WODM_GETPOS         11
#define WODM_BREAKLOOP      18

/* Open descriptor structures passed by MMSYSTEM. */
#pragma pack(push, 1)

typedef struct midiopendesc_tag {
    HMIDI          hMidi;
    DWORD          dwCallback;
    DWORD          dwInstance;
    DWORD          dnDevNode;
    DWORD          cIds;
    DWORD          rgIds;
} MIDIOPENDESC, FAR *LPMIDIOPENDESC;

typedef struct waveopendesc_tag {
    HWAVE          hWave;
    const WAVEFORMAT FAR *lpFormat;
    DWORD          dwCallback;
    DWORD          dwInstance;
    UINT           uMappedDeviceID;
} WAVEOPENDESC, FAR *LPWAVEOPENDESC;

#pragma pack(pop)

/* Win16 MMSYSTEM export for driver callbacks. */
BOOL WINAPI DriverCallback(DWORD dwCallback, UINT uFlags, HANDLE hDevice,
                           UINT uMessage, DWORD dwUser, DWORD dwParam1,
                           DWORD dwParam2);

/* Optional WAVE_FORMAT_PCM constants if missing. */
#ifndef WAVE_FORMAT_1M08
#define WAVE_FORMAT_1M08    0x00000001
#define WAVE_FORMAT_1S08    0x00000002
#define WAVE_FORMAT_1M16    0x00000004
#define WAVE_FORMAT_1S16    0x00000008
#define WAVE_FORMAT_2M08    0x00000010
#define WAVE_FORMAT_2S08    0x00000020
#define WAVE_FORMAT_2M16    0x00000040
#define WAVE_FORMAT_2S16    0x00000080
#endif

#ifndef MOD_MIDIPORT
#define MOD_MIDIPORT        1
#endif

#ifndef WAVERR_BADFORMAT
#define WAVERR_BADFORMAT    (WAVERR_BASE + 0)
#define WAVERR_STILLPLAYING (WAVERR_BASE + 1)
#define WAVERR_UNPREPARED   (WAVERR_BASE + 2)
#endif

#ifndef WHDR_DONE
#define WHDR_DONE           0x00000001
#define WHDR_PREPARED       0x00000002
#define WHDR_BEGINLOOP      0x00000004
#define WHDR_ENDLOOP        0x00000008
#define WHDR_INQUEUE        0x00000010
#endif

#ifndef MHDR_DONE
#define MHDR_DONE           0x00000001
#define MHDR_PREPARED       0x00000002
#define MHDR_INQUEUE        0x00000004
#endif

#endif /* SND2LPT_MMDDK16_H */

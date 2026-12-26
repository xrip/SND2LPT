/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <conio.h>
#include "../common/mmddk16.h"
#include "../common/snd2lpt_core.h"
#include "vxd_client16.h"

extern snd2lpt_config_t g_drv_cfg;

static BOOL  g_midi_open = FALSE;
static DWORD g_midi_cb   = 0UL;
static DWORD g_midi_inst = 0UL;
static DWORD g_midi_flags = 0UL;
static HMIDI g_midi_hm   = NULL;

/* Fallback direct LPT sender for Win3.1 Standard Mode (no VxD). */
static void direct_midi_byte(s2l_u8 b) {
    WORD base = g_drv_cfg.lpt_port;
    outp(base, b);
    outp((WORD)(base + 2u), 0x01u);
    (void)inp((WORD)(base + 2u));
    outp((WORD)(base + 2u), 0x05u);
}

static void midi_notify(UINT msg, DWORD p1, DWORD p2) {
    if (g_midi_cb) {
        DriverCallback(g_midi_cb, LOWORD(g_midi_flags), (HANDLE)g_midi_hm,
                       msg, g_midi_inst, p1, p2);
    }
}

static void midi_send_raw(const s2l_u8 FAR *buf, s2l_u16 len) {
    if (vxd16_is_connected()) {
        s2l_u16 off = 0u;
        while (off < len) {
            s2l_u16 chunk = (s2l_u16)(len - off);
            if (chunk > SND2LPT_MIDI_MAX_CHUNK) {
                chunk = SND2LPT_MIDI_MAX_CHUNK;
            }
            vxd16_midi_write(buf + off, chunk);
            off = (s2l_u16)(off + chunk);
        }
    } else {
        s2l_u16 i;
        for (i = 0u; i < len; i++) {
            direct_midi_byte(buf[i]);
        }
    }
}

void drv_midi_cleanup(void) {
    if (g_midi_open) {
        if (vxd16_is_connected()) {
            vxd16_midi_reset();
        }
        g_midi_open = FALSE;
    }
}

DWORD CALLBACK _export modMessage(UINT uDeviceID, UINT uMessage, DWORD dwUser,
                                  DWORD dwParam1, DWORD dwParam2) {
    (void)dwUser;
    if (uDeviceID != 0u && uMessage != MODM_GETNUMDEVS) {
        return MMSYSERR_BADDEVICEID;
    }

    switch (uMessage) {
    case MODM_GETNUMDEVS:
        return 1UL;

    case MODM_GETDEVCAPS: {
        LPMIDIOUTCAPS caps = (LPMIDIOUTCAPS)dwParam1;
        if (!caps || dwParam2 < sizeof(MIDIOUTCAPS)) {
            return MMSYSERR_INVALPARAM;
        }
        s2l_memset(caps, 0, sizeof(MIDIOUTCAPS));
        caps->wMid           = 0xFFFFu;
        caps->wPid           = 0x0001u;
        caps->vDriverVersion = 0x0100u;
        lstrcpy(caps->szPname, "SND2LPT General MIDI");
        caps->wTechnology    = MOD_MIDIPORT;
        caps->wVoices        = 0u;
        caps->wNotes         = 0u;
        caps->wChannelMask   = 0xFFFFu;
        caps->dwSupport      = 0UL;
        return MMSYSERR_NOERROR;
    }

    case MODM_OPEN: {
        LPMIDIOPENDESC desc = (LPMIDIOPENDESC)dwParam1;
        if (g_midi_open) {
            return MMSYSERR_ALLOCATED;
        }
        if (!desc) {
            return MMSYSERR_INVALPARAM;
        }
        g_midi_hm    = desc->hMidi;
        g_midi_cb    = desc->dwCallback;
        g_midi_inst  = desc->dwInstance;
        g_midi_flags = dwParam2;
        g_midi_open  = TRUE;
        vxd16_connect();
        midi_notify(MOM_OPEN, 0UL, 0UL);
        return MMSYSERR_NOERROR;
    }

    case MODM_CLOSE:
        if (!g_midi_open) {
            return MMSYSERR_INVALHANDLE;
        }
        midi_notify(MOM_CLOSE, 0UL, 0UL);
        g_midi_open = FALSE;
        return MMSYSERR_NOERROR;

    case MODM_DATA: {
        s2l_u8 b[3];
        s2l_u8 len;
        if (!g_midi_open) {
            return MMSYSERR_INVALHANDLE;
        }
        b[0] = (s2l_u8)(dwParam1 & 0xFFu);
        b[1] = (s2l_u8)((dwParam1 >> 8) & 0xFFu);
        b[2] = (s2l_u8)((dwParam1 >> 16) & 0xFFu);
        len = snd2lpt_midi_short_len(b[0]);
        if (len > 0u) {
            midi_send_raw(b, len);
        }
        return MMSYSERR_NOERROR;
    }

    case MODM_LONGDATA: {
        LPMIDIHDR hdr = (LPMIDIHDR)dwParam1;
        if (!g_midi_open) {
            return MMSYSERR_INVALHANDLE;
        }
        if (!hdr || !(hdr->dwFlags & MHDR_PREPARED)) {
            return MIDIERR_UNPREPARED;
        }
        if (hdr->lpData && hdr->dwBufferLength > 0UL) {
            s2l_u32 remain = hdr->dwBufferLength;
            const s2l_u8 FAR *p = (const s2l_u8 FAR *)hdr->lpData;
            while (remain > 0UL) {
                s2l_u16 chunk = (remain > SND2LPT_MIDI_MAX_CHUNK)
                                ? SND2LPT_MIDI_MAX_CHUNK : (s2l_u16)remain;
                midi_send_raw(p, chunk);
                p += chunk;
                remain -= chunk;
            }
        }
        hdr->dwFlags &= ~MHDR_INQUEUE;
        hdr->dwFlags |= MHDR_DONE;
        midi_notify(MOM_DONE, dwParam1, 0UL);
        return MMSYSERR_NOERROR;
    }

    case MODM_RESET: {
        /* All Sound Off / Reset Controllers on all 16 channels. */
        s2l_u8 ch;
        s2l_u8 msg[3];
        if (!g_midi_open) {
            return MMSYSERR_INVALHANDLE;
        }
        for (ch = 0u; ch < 16u; ch++) {
            msg[0] = (s2l_u8)(0xB0u | ch);
            msg[1] = 123u;
            msg[2] = 0u;
            midi_send_raw(msg, 3u);
            msg[1] = 121u;
            midi_send_raw(msg, 3u);
        }
        return MMSYSERR_NOERROR;
    }

    default:
        return MMSYSERR_NOTSUPPORTED;
    }
}

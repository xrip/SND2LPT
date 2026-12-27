/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <dos.h>
#include "../common/mmddk16.h"
#include "../common/snd2lpt_core.h"
#include "vxd_client16.h"

static BOOL  g_midi_open = FALSE;
static DWORD g_midi_cb   = 0UL;
static DWORD g_midi_inst = 0UL;
static DWORD g_midi_flags = 0UL;
static HMIDI g_midi_hm   = NULL;

static void midi_notify(UINT msg, DWORD p1, DWORD p2) {
    if (g_midi_cb) {
        DriverCallback(g_midi_cb, LOWORD(g_midi_flags), (HANDLE)g_midi_hm,
                       msg, g_midi_inst, p1, p2);
    }
}

static BOOL midi_send_raw(const s2l_u8 FAR *buf, s2l_u16 len) {
    return vxd16_midi_write(buf, len) == SND2LPT_OK;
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
        snd2lpt_status_t st;
        if (g_midi_open) {
            return MMSYSERR_ALLOCATED;
        }
        if (!desc) {
            return MMSYSERR_INVALPARAM;
        }
        if (!vxd16_connect() || vxd16_get_status(&st) != SND2LPT_OK ||
            !(st.supported_mask & st.config.enabled_mask & SND2LPT_MIDI_MASK)) {
            return MMSYSERR_NODRIVER;
        }
        g_midi_hm    = desc->hMidi;
        g_midi_cb    = desc->dwCallback;
        g_midi_inst  = desc->dwInstance;
        g_midi_flags = dwParam2;
        g_midi_open  = TRUE;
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
        if (len && !midi_send_raw(b, len)) {
            return MIDIERR_NOTREADY;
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
            const s2l_u8 __huge *p = (const s2l_u8 __huge *)hdr->lpData;
            while (remain > 0UL) {
                s2l_u32 seg_left = 0x10000UL - (s2l_u32)FP_OFF(p);
                s2l_u32 limit = (remain < seg_left) ? remain : seg_left;
                s2l_u16 chunk = (limit > SND2LPT_MIDI_MAX_CHUNK)
                                ? SND2LPT_MIDI_MAX_CHUNK : (s2l_u16)limit;
                if (!midi_send_raw((const s2l_u8 FAR *)p, chunk)) {
                    return MIDIERR_NOTREADY;
                }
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
        /* All Sound Off / Reset Controllers on all 16 channels in one VxD call. */
        s2l_u8 ch;
        s2l_u8 buf[16 * 6];
        s2l_u8 *p = buf;
        if (!g_midi_open) {
            return MMSYSERR_INVALHANDLE;
        }
        for (ch = 0u; ch < 16u; ch++) {
            s2l_u8 cc = (s2l_u8)(0xB0u | ch);
            *p++ = cc; *p++ = 123u; *p++ = 0u;
            *p++ = cc; *p++ = 121u; *p++ = 0u;
        }
        if (!midi_send_raw(buf, (s2l_u16)sizeof(buf))) {
            return MIDIERR_NOTREADY;
        }
        return MMSYSERR_NOERROR;
    }

    default:
        return MMSYSERR_NOTSUPPORTED;
    }
}

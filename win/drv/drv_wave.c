/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include "../common/mmddk16.h"
#include "../common/snd2lpt_core.h"
#include "vxd_client16.h"

static BOOL      g_wave_open    = FALSE;
static BOOL      g_wave_paused  = FALSE;
static BOOL      g_wave_started = FALSE;
static HWAVE     g_wave_hw     = NULL;
static DWORD     g_wave_cb     = 0UL;
static DWORD     g_wave_inst   = 0UL;
static DWORD     g_wave_flags  = 0UL;
static LPWAVEHDR g_q_head      = NULL;
static LPWAVEHDR g_q_tail      = NULL;
static DWORD     g_hdr_off     = 0UL;
static DWORD     g_bytes_fed   = 0UL;
static UINT      g_timer_id    = 0u;
static snd2lpt_wave_write_t g_chunk;

void CALLBACK _export WaveTimerProc(UINT uID, UINT uMsg, DWORD dwUser, DWORD dw1, DWORD dw2);

static void wave_notify(UINT msg, DWORD p1, DWORD p2) {
    if (g_wave_cb) {
        DriverCallback(g_wave_cb, LOWORD(g_wave_flags), (HANDLE)g_wave_hw,
                       msg, g_wave_inst, p1, p2);
    }
}

static void wave_start_timer(void) {
    if (g_timer_id == 0u) {
        g_timer_id = timeSetEvent(10u, 2u, (LPTIMECALLBACK)WaveTimerProc, 0UL, TIME_PERIODIC);
    }
}

static void wave_stop_timer(void) {
    if (g_timer_id != 0u) {
        timeKillEvent(g_timer_id);
        g_timer_id = 0u;
    }
}

static void wave_pump(void) {
    while (g_q_head != NULL && !g_wave_paused) {
        LPWAVEHDR hdr = g_q_head;
        DWORD remain = hdr->dwBufferLength - g_hdr_off;
        s2l_u16 to_send;
        s2l_u32 wrote = 0UL;

        if (remain == 0UL) {
            g_q_head = hdr->lpNext;
            if (!g_q_head) {
                g_q_tail = NULL;
            }
            hdr->lpNext = NULL;
            hdr->dwFlags &= ~WHDR_INQUEUE;
            hdr->dwFlags |= WHDR_DONE;
            g_hdr_off = 0UL;
            wave_notify(WOM_DONE, (DWORD)hdr, 0UL);
            continue;
        }

        to_send = (remain > SND2LPT_WAVE_MAX_CHUNK) ? SND2LPT_WAVE_MAX_CHUNK : (s2l_u16)remain;
        g_chunk.length   = to_send;
        g_chunk.reserved = 0u;
        s2l_memcpy(g_chunk.data, (const s2l_u8 FAR *)hdr->lpData + g_hdr_off, to_send);

        if (vxd16_wave_write(&g_chunk, (s2l_u16)(4u + to_send), &wrote) != SND2LPT_OK || wrote == 0UL) {
            break;
        }
        g_hdr_off   += wrote;
        g_bytes_fed += wrote;
        if (wrote < to_send) {
            break;
        }
    }
    if (g_q_head == NULL) {
        wave_stop_timer();
    }
}

void CALLBACK _export WaveTimerProc(UINT uID, UINT uMsg, DWORD dwUser, DWORD dw1, DWORD dw2) {
    (void)uID;
    (void)uMsg;
    (void)dwUser;
    (void)dw1;
    (void)dw2;
    if (g_wave_open && !g_wave_paused) {
        wave_pump();
    }
}

static void wave_flush_queue(void) {
    while (g_q_head != NULL) {
        LPWAVEHDR hdr = g_q_head;
        g_q_head = hdr->lpNext;
        hdr->lpNext = NULL;
        hdr->dwFlags &= ~WHDR_INQUEUE;
        hdr->dwFlags |= WHDR_DONE;
        wave_notify(WOM_DONE, (DWORD)hdr, 0UL);
    }
    g_q_tail  = NULL;
    g_hdr_off = 0UL;
}

void drv_wave_cleanup(void) {
    wave_stop_timer();
    if (g_wave_open) {
        if (vxd16_is_connected()) {
            vxd16_wave_ctrl(SND2LPT_WCMD_CLOSE, NULL);
        }
        wave_flush_queue();
        g_wave_started = FALSE;
        g_wave_open = FALSE;
    }
}

static BOOL check_pcm_format(const WAVEFORMAT FAR *wf) {
    const PCMWAVEFORMAT FAR *pcm;
    if (!wf || wf->wFormatTag != WAVE_FORMAT_PCM) {
        return FALSE;
    }
    if (wf->nChannels != 1u && wf->nChannels != 2u) {
        return FALSE;
    }
    if (wf->nSamplesPerSec < 4000UL || wf->nSamplesPerSec > 44100UL) {
        return FALSE;
    }
    pcm = (const PCMWAVEFORMAT FAR *)wf;
    if (pcm->wBitsPerSample != 8u && pcm->wBitsPerSample != 16u) {
        return FALSE;
    }
    return TRUE;
}

DWORD CALLBACK _export wodMessage(UINT uDeviceID, UINT uMessage, DWORD dwUser,
                                  DWORD dwParam1, DWORD dwParam2) {
    (void)dwUser;
    if (uDeviceID != 0u && uMessage != WODM_GETNUMDEVS) {
        return MMSYSERR_BADDEVICEID;
    }

    switch (uMessage) {
    case WODM_GETNUMDEVS:
        return 1UL;

    case WODM_GETDEVCAPS: {
        LPWAVEOUTCAPS caps = (LPWAVEOUTCAPS)dwParam1;
        if (!caps || dwParam2 < sizeof(WAVEOUTCAPS)) {
            return MMSYSERR_INVALPARAM;
        }
        s2l_memset(caps, 0, sizeof(WAVEOUTCAPS));
        caps->wMid           = 0xFFFFu;
        caps->wPid           = 0x0002u;
        caps->vDriverVersion = 0x0100u;
        lstrcpy(caps->szPname, "SND2LPT Wave DAC");
        caps->dwFormats      = WAVE_FORMAT_1M08 | WAVE_FORMAT_1S08 |
                               WAVE_FORMAT_1M16 | WAVE_FORMAT_1S16 |
                               WAVE_FORMAT_2M08 | WAVE_FORMAT_2S08 |
                               WAVE_FORMAT_2M16 | WAVE_FORMAT_2S16;
        caps->wChannels      = 2u;
        caps->dwSupport      = 0UL;
        return MMSYSERR_NOERROR;
    }

    case WODM_OPEN: {
        LPWAVEOPENDESC desc = (LPWAVEOPENDESC)dwParam1;
        const PCMWAVEFORMAT FAR *pcm;
        snd2lpt_wave_open_t wo;

        if (!desc || !check_pcm_format(desc->lpFormat)) {
            return WAVERR_BADFORMAT;
        }
        if (dwParam2 & WAVE_FORMAT_QUERY) {
            return MMSYSERR_NOERROR;
        }
        if (!vxd16_is_connected()) {
            return MMSYSERR_NODRIVER;
        }
        if (g_wave_open) {
            return MMSYSERR_ALLOCATED;
        }

        pcm = (const PCMWAVEFORMAT FAR *)desc->lpFormat;
        wo.sample_rate     = pcm->wf.nSamplesPerSec;
        wo.channels        = (s2l_u8)pcm->wf.nChannels;
        wo.bits_per_sample = (s2l_u8)pcm->wBitsPerSample;
        wo.reserved        = 0u;
        if (vxd16_wave_open(&wo) != SND2LPT_OK) {
            return MMSYSERR_ERROR;
        }

        g_wave_hw      = desc->hWave;
        g_wave_cb      = desc->dwCallback;
        g_wave_inst    = desc->dwInstance;
        g_wave_flags   = dwParam2;
        g_q_head       = NULL;
        g_q_tail       = NULL;
        g_hdr_off      = 0UL;
        g_bytes_fed    = 0UL;
        g_wave_paused  = FALSE;
        g_wave_started = FALSE;
        g_wave_open    = TRUE;

        wave_notify(WOM_OPEN, 0UL, 0UL);
        return MMSYSERR_NOERROR;
    }

    case WODM_CLOSE:
        if (!g_wave_open) {
            return MMSYSERR_INVALHANDLE;
        }
        if (g_q_head != NULL) {
            return WAVERR_STILLPLAYING;
        }
        wave_stop_timer();
        vxd16_wave_ctrl(SND2LPT_WCMD_CLOSE, NULL);
        wave_notify(WOM_CLOSE, 0UL, 0UL);
        g_wave_started = FALSE;
        g_wave_open = FALSE;
        return MMSYSERR_NOERROR;

    case WODM_WRITE: {
        LPWAVEHDR hdr = (LPWAVEHDR)dwParam1;
        if (!g_wave_open) {
            return MMSYSERR_INVALHANDLE;
        }
        if (!hdr || !(hdr->dwFlags & WHDR_PREPARED)) {
            return WAVERR_UNPREPARED;
        }
        if (!g_wave_paused && !g_wave_started && hdr->dwBufferLength != 0UL) {
            if (vxd16_wave_ctrl(SND2LPT_WCMD_START, NULL) != SND2LPT_OK) {
                return MMSYSERR_ERROR;
            }
            g_wave_started = TRUE;
        }
        hdr->dwFlags &= ~WHDR_DONE;
        hdr->dwFlags |= WHDR_INQUEUE;
        hdr->lpNext   = NULL;
        if (g_q_tail) {
            g_q_tail->lpNext = hdr;
        } else {
            g_q_head = hdr;
        }
        g_q_tail = hdr;
        wave_pump();
        if (!g_wave_paused && g_q_head != NULL) {
            wave_start_timer();
        }
        return MMSYSERR_NOERROR;
    }

    case WODM_PAUSE:
        if (!g_wave_open) {
            return MMSYSERR_INVALHANDLE;
        }
        g_wave_paused = TRUE;
        g_wave_started = FALSE;
        wave_stop_timer();
        vxd16_wave_ctrl(SND2LPT_WCMD_PAUSE, NULL);
        return MMSYSERR_NOERROR;

    case WODM_RESTART:
        if (!g_wave_open) {
            return MMSYSERR_INVALHANDLE;
        }
        if (!g_wave_paused) return MMSYSERR_NOERROR;
        if (g_q_head != NULL || g_bytes_fed != 0UL) {
            if (vxd16_wave_ctrl(SND2LPT_WCMD_RESTART, NULL) != SND2LPT_OK) return MMSYSERR_ERROR;
            g_wave_started = TRUE;
        }
        g_wave_paused = FALSE;
        wave_pump();
        if (g_q_head != NULL) wave_start_timer();
        return MMSYSERR_NOERROR;

    case WODM_RESET:
        if (!g_wave_open) {
            return MMSYSERR_INVALHANDLE;
        }
        wave_stop_timer();
        vxd16_wave_ctrl(SND2LPT_WCMD_RESET, NULL);
        wave_flush_queue();
        g_bytes_fed = 0UL;
        g_wave_paused = FALSE;
        g_wave_started = FALSE;
        return MMSYSERR_NOERROR;

    case WODM_BREAKLOOP:
        return MMSYSERR_NOERROR;

    case WODM_GETPOS: {
        LPMMTIME mmt = (LPMMTIME)dwParam1;
        snd2lpt_wave_pos_t pos;
        if (!g_wave_open || !mmt) {
            return MMSYSERR_INVALPARAM;
        }
        pos.bytes_played = g_bytes_fed;
        pos.ring_buffered = 0UL;
        vxd16_wave_getpos(&pos);
        mmt->wType = TIME_BYTES;
        mmt->u.cb  = pos.bytes_played;
        return MMSYSERR_NOERROR;
    }

    default:
        return MMSYSERR_NOTSUPPORTED;
    }
}

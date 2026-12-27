/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <dos.h>
#include "vxd_client16.h"

static DWORD g_vxd_entry = 0UL;
static BOOL  g_vxd_probed = FALSE;

BOOL vxd16_connect(void) {
    WORD seg_val = 0;
    WORD off_val = 0;
    WORD dev_id  = SND2LPT_VXD_ID;

    g_vxd_probed = TRUE;
    g_vxd_entry  = 0UL;

    _asm {
        push es
        push di
        mov  ax, 1684h
        mov  bx, dev_id
        xor  di, di
        mov  es, di
        int  2Fh
        mov  ax, es
        mov  seg_val, ax
        mov  off_val, di
        pop  di
        pop  es
    }

    if (seg_val != 0 || off_val != 0) {
        g_vxd_entry = MAKELONG(off_val, seg_val);
        return TRUE;
    }
    return FALSE;
}

BOOL vxd16_is_connected(void) {
    if (!g_vxd_probed) {
        return vxd16_connect();
    }
    return (g_vxd_entry != 0UL);
}

static s2l_u16 vxd16_invoke(DWORD entry, snd2lpt_pm_req_t FAR *req) {
    WORD req_seg = FP_SEG(req);
    WORD req_off = FP_OFF(req);
    WORD res     = SND2LPT_ERR_BUSY;
    DWORD fn     = entry;

    _asm {
        push es
        push bx
        mov  ax, req_seg
        mov  es, ax
        mov  bx, req_off
        call dword ptr fn
        mov  res, ax
        pop  bx
        pop  es
    }
    return res;
}

s2l_u16 vxd16_call(s2l_u16 fn, const void FAR *in_buf, s2l_u16 in_len,
                   void FAR *out_buf, s2l_u16 out_len, s2l_u16 FAR *bytes_ret) {
    snd2lpt_pm_req_t req;
    s2l_u16 st;

    if (!vxd16_is_connected()) {
        return SND2LPT_ERR_BUSY;
    }
    req.sig       = SND2LPT_API_SIG;
    req.fn        = fn;
    req.in_off    = in_buf  ? FP_OFF(in_buf)  : 0;
    req.in_seg    = in_buf  ? FP_SEG(in_buf)  : 0;
    req.in_len    = in_len;
    req.out_off   = out_buf ? FP_OFF(out_buf) : 0;
    req.out_seg   = out_buf ? FP_SEG(out_buf) : 0;
    req.out_len   = out_len;
    req.bytes_ret = 0;
    req.status    = 0;

    st = vxd16_invoke(g_vxd_entry, &req);
    if (bytes_ret) {
        *bytes_ret = req.bytes_ret;
    }
    return st;
}

s2l_u16 vxd16_get_status(snd2lpt_status_t FAR *st) {
    s2l_u16 ret = 0;
    s2l_u16 rc = vxd16_call(SND2LPT_FN_GET_STATUS, NULL, 0, st, sizeof(*st), &ret);
    if (rc == SND2LPT_OK && (ret != sizeof(*st) || st->version != SND2LPT_PROTO_VER)) {
        return SND2LPT_ERR_BAD_SIZE;
    }
    return rc;
}

s2l_u16 vxd16_set_mode(s2l_u8 mode, snd2lpt_status_t FAR *st) {
    s2l_u16 ret = 0;
    return vxd16_call(SND2LPT_FN_SET_MODE, &mode, 1, st, st ? sizeof(*st) : 0, &ret);
}

s2l_u16 vxd16_set_config(const snd2lpt_config_t FAR *cfg, snd2lpt_status_t FAR *st) {
    s2l_u16 ret = 0;
    return vxd16_call(SND2LPT_FN_SET_CONFIG, cfg, sizeof(*cfg), st, st ? sizeof(*st) : 0, &ret);
}

s2l_u16 vxd16_midi_write(const s2l_u8 FAR *buf, s2l_u16 len) {
    return vxd16_call(SND2LPT_FN_MIDI_WRITE, buf, len, NULL, 0, NULL);
}

s2l_u16 vxd16_midi_reset(void) {
    return vxd16_call(SND2LPT_FN_MIDI_RESET, NULL, 0, NULL, 0, NULL);
}

s2l_u16 vxd16_wave_open(const snd2lpt_wave_open_t FAR *wo) {
    return vxd16_call(SND2LPT_FN_WAVE_OPEN, wo, sizeof(*wo), NULL, 0, NULL);
}

s2l_u16 vxd16_wave_write(const snd2lpt_wave_write_t FAR *ww, s2l_u16 total_len, s2l_u32 FAR *wrote) {
    s2l_u16 ret = 0;
    return vxd16_call(SND2LPT_FN_WAVE_WRITE, ww, total_len, wrote, wrote ? 4 : 0, &ret);
}

s2l_u16 vxd16_wave_ctrl(s2l_u8 cmd, s2l_u32 FAR *pos_out) {
    s2l_u16 ret = 0;
    return vxd16_call(SND2LPT_FN_WAVE_CTRL, &cmd, 1, pos_out, pos_out ? 4 : 0, &ret);
}

s2l_u16 vxd16_wave_getpos(snd2lpt_wave_pos_t FAR *pos) {
    s2l_u16 ret = 0;
    return vxd16_call(SND2LPT_FN_WAVE_GETPOS, NULL, 0, pos, sizeof(*pos), &ret);
}

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_VXD_CLIENT16_H
#define SND2LPT_VXD_CLIENT16_H

#include <windows.h>
#include "../common/snd2lpt_proto.h"

BOOL    vxd16_connect(void);
BOOL    vxd16_is_connected(void);
s2l_u16 vxd16_call(s2l_u16 fn, const void FAR *in_buf, s2l_u16 in_len,
                   void FAR *out_buf, s2l_u16 out_len, s2l_u16 FAR *bytes_ret);

s2l_u16 vxd16_get_status(snd2lpt_status_t FAR *st);
s2l_u16 vxd16_set_mode(s2l_u8 mode, snd2lpt_status_t FAR *st);
s2l_u16 vxd16_set_config(const snd2lpt_config_t FAR *cfg, snd2lpt_status_t FAR *st);
s2l_u16 vxd16_midi_write(const s2l_u8 FAR *buf, s2l_u16 len);
s2l_u16 vxd16_midi_reset(void);
s2l_u16 vxd16_wave_open(const snd2lpt_wave_open_t FAR *wo);
s2l_u16 vxd16_wave_write(const snd2lpt_wave_write_t FAR *ww, s2l_u16 total_len, s2l_u32 FAR *wrote);
s2l_u16 vxd16_wave_ctrl(s2l_u8 cmd, s2l_u32 FAR *pos_out);
s2l_u16 vxd16_wave_getpos(snd2lpt_wave_pos_t FAR *pos);

#endif /* SND2LPT_VXD_CLIENT16_H */

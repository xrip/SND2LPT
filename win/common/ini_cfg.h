/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_INI_CFG_H
#define SND2LPT_INI_CFG_H

#include "snd2lpt_proto.h"

void snd2lpt_ini_load(snd2lpt_config_t *cfg);
void snd2lpt_ini_save(const snd2lpt_config_t *cfg);

const char *snd2lpt_dev_name(s2l_u8 mode);
const char *snd2lpt_dev_short_name(s2l_u8 mode);
s2l_u16     snd2lpt_parse_hex16(const char *s, s2l_u16 fallback);
void        snd2lpt_fmt_hex16(char *out, s2l_u16 val);
void        snd2lpt_fmt_dec(char *out, s2l_u32 val);

#endif /* SND2LPT_INI_CFG_H */

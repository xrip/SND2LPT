/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_CFG_DLG_H
#define SND2LPT_CFG_DLG_H

#include <windows.h>
#include "snd2lpt_proto.h"

void snd2lpt_dlg_init_combos(HWND hDlg);
void snd2lpt_dlg_load(HWND hDlg, const snd2lpt_config_t *cfg, s2l_u16 supported);
void snd2lpt_dlg_save(HWND hDlg, snd2lpt_config_t *cfg);

#endif /* SND2LPT_CFG_DLG_H */

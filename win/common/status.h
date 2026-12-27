/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_STATUS_H
#define SND2LPT_STATUS_H

#include <windows.h>
#include "snd2lpt_proto.h"

BOOL snd2lpt_test_pins(BOOL start, snd2lpt_pins_t *pins);
void snd2lpt_show_status(HINSTANCE instance, HWND owner, LPCSTR status);

#endif

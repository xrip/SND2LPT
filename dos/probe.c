/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <conio.h>
#define probe_in inp
#define probe_out outp
#include "../common/lpt_probe.h"

uint32_t lpt_probe(uint16_t port) {
    return probe_modes(port);
}

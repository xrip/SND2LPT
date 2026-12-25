/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * SND2LPT — Simplified bare-metal DOS LPT audio emulator for CH32V003F4P6 (48 MHz RV32EC).
 * Supports two 16 KB Flash / 2 KB SRAM editions: PSG Edition and OPL2 Edition.
 */

#include "ch32_config.h"
#include "ch32_hal.h"
#include "ch32_devices.h"

int main(void) {
    vox_hal_init();
    vox_devices_init(CH32_DEFAULT_DEV);

    for (;;) {
        vox_device_poll();
    }
}

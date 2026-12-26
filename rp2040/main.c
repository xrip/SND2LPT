/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * SND2LPT for RP2040 with an I2S DAC or stereo PWM output on GP26/GP27.
 * The synth kernels are shared with the PY32 port.
 */
#include "rp2040_devices.h"
#include "rp2040_hal.h"

int main(void) {
    vox_hal_init();
    vox_devices_init();

    for (;;) {
        vox_device_poll();
    }
}

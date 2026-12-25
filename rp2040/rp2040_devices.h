/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_RP2040_DEVICES_H
#define SND2LPT_RP2040_DEVICES_H

void vox_devices_init(void);

/* Called continuously from main loop to feed synths and check mode switches. */
void vox_device_poll(void);

#endif /* SND2LPT_RP2040_DEVICES_H */

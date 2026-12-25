/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_DEVICES_H
#define SND2LPT_DEVICES_H

#include "py32_config.h"

void vox_devices_init(vox_dev_id_t initial_dev);

/* Called continuously from main loop to feed synths and check mode switches. */
void vox_device_poll(void);

#endif /* SND2LPT_DEVICES_H */

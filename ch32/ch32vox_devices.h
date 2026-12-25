/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef CH32VOX_DEVICES_H
#define CH32VOX_DEVICES_H

#include "ch32vox_config.h"

void vox_devices_init(vox_dev_id_t initial_dev);
void vox_device_poll(void);

#endif /* CH32VOX_DEVICES_H */

/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef PY32VOX_DEVICES_H
#define PY32VOX_DEVICES_H

#include <stdint.h>
#include "py32vox_config.h"

void vox_devices_init(vox_dev_id_t initial_dev);
void vox_device_select(vox_dev_id_t dev);
vox_dev_id_t vox_device_current(void);
const char *vox_device_name(vox_dev_id_t dev);

/* Called continuously from main loop to feed synths and check mode switches. */
void vox_device_poll(void);

#if PY32VOX_BENCH
void vox_bench_run_all(void);
void vox_bench_toggle_demo(void);
void vox_bench_hw_test(void);
void vox_bench_lpt(void);
#endif

#endif /* PY32VOX_DEVICES_H */

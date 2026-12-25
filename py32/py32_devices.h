/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_DEVICES_H
#define SND2LPT_DEVICES_H

#include <stdint.h>
#include "py32_config.h"

void vox_devices_init(vox_dev_id_t initial_dev);
#if SND2LPT_BENCH
void vox_device_select(vox_dev_id_t dev);
vox_dev_id_t vox_device_current(void);
const char *vox_device_name(vox_dev_id_t dev);
#endif

/* Called continuously from main loop to feed synths and check mode switches. */
void vox_device_poll(void);

#if SND2LPT_BENCH
void vox_bench_run_all(void);
void vox_bench_toggle_demo(void);
void vox_bench_hw_test(void);
void vox_bench_lpt(void);
#endif

#endif /* SND2LPT_DEVICES_H */

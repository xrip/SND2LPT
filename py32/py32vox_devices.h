#ifndef PY32VOX_DEVICES_H
#define PY32VOX_DEVICES_H

#include "py32vox_config.h"

void vox_devices_init(vox_dev_id_t initial_dev);
void vox_device_select(vox_dev_id_t dev);

/* Called continuously from main loop to feed synths and check mode switches. */
void vox_device_poll(void);

#endif /* PY32VOX_DEVICES_H */

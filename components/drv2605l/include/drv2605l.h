// TI DRV2605L haptic driver for a 1040 LRA motor, on the ESP-IDF i2c_master driver.
// Own driver: there is no maintained ESP-IDF component for it, and we need only LRA setup,
// auto-calibration and real-time playback (RTP), where the firmware sets the amplitude directly.
#pragma once

#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

typedef struct {
    i2c_master_dev_handle_t dev;
} drv2605l_t;

esp_err_t drv2605l_init(drv2605l_t *drv, i2c_master_bus_handle_t bus, uint8_t address);

// Auto-calibration for the LRA (rated 2.5 Vrms, ~175 Hz). Run once with the motor mounted.
esp_err_t drv2605l_calibrate(drv2605l_t *drv);

// Real-time playback amplitude, 0 (off) to 127 (full).
esp_err_t drv2605l_set_level(drv2605l_t *drv, uint8_t level);

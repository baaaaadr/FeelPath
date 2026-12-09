// TI DRV2605L haptic driver for an LRA motor, on the ESP-IDF i2c_master driver.
// Own driver: there is no maintained ESP-IDF component for it, and we need only LRA setup,
// auto-calibration and real-time playback (RTP), where the firmware sets the amplitude directly.
//
// Based on the hardware test (tests/hardware/main/test_haptic.c):
//  - LRA rated 2.0 Vrms, overdrive 2.8 Vpeak, resonance ~205 Hz, closed loop
//  - every I2C transfer is retried, because the motor adds noise on the bus
//  - the chip can reset itself when a motor starts (supply dip on VIN). The driver detects it
//    (the LRA bit of FEEDBACK falls back to 0) and restores the configuration and calibration.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

typedef struct {
    i2c_master_dev_handle_t dev;
    bool calibrated;
    // Auto-calibration results, restored after a reset.
    uint8_t cal_comp;
    uint8_t cal_bemf;
    uint8_t cal_bemf_gain;
    uint32_t reset_count;  // number of self-resets detected
    uint8_t last_level;
} drv2605l_t;

// Finds the chip, configures it for the LRA, runs the auto-calibration (the motor buzzes for
// about 1 s) and leaves it in real-time playback mode, motor off.
// ESP_ERR_NOT_FOUND if nothing answers. A failed calibration is logged but not fatal:
// the motor still works, possibly weaker.
esp_err_t drv2605l_init(drv2605l_t *drv, i2c_master_bus_handle_t bus, uint8_t address, uint32_t scl_hz);

// Auto-calibration (the motor buzzes ~1 s). Calibrate with the motor in its final mount:
// the resonance depends on the mass around it. Called by drv2605l_init().
esp_err_t drv2605l_calibrate(drv2605l_t *drv);

// Real-time playback amplitude, 0 (off) to 255 (full).
esp_err_t drv2605l_set_level(drv2605l_t *drv, uint8_t level);

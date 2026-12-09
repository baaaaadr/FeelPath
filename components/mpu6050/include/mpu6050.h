// MPU6050 IMU (GY-521) on the ESP-IDF i2c_master driver.
// Own driver: we need only a few registers (wake-up, ranges, 14-byte data read). The common
// community MPU6050 components use the legacy I2C driver, which cannot share the firmware
// with the i2c_master driver the DRV2605L uses.
//
// Settings: accelerometer +/-4 g (cane taps can exceed 2 g), gyroscope +/-500 deg/s,
// digital low-pass filter ~44 Hz, 100 Hz internal sample rate.
#pragma once

#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

typedef struct {
    i2c_master_dev_handle_t dev;
    uint8_t who_am_i;  // 0x68 on a genuine MPU6050; clones often report 0x70, 0x72 or 0x98
} mpu6050_t;

typedef struct {
    float ax, ay, az;  // g
    float gx, gy, gz;  // deg/s
    float temperature_c;
    // Tilt from gravity alone: correct when the cane is still, noisy while it swings.
    // Signs depend on how the board is mounted on the cane.
    float pitch_deg;
    float roll_deg;
} mpu6050_reading_t;

// ESP_ERR_NOT_FOUND if nothing answers at the address.
esp_err_t mpu6050_init(mpu6050_t *imu, i2c_master_bus_handle_t bus, uint8_t address, uint32_t scl_hz);
esp_err_t mpu6050_read(mpu6050_t *imu, mpu6050_reading_t *out);

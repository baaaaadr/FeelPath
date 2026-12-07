// MPU6050 IMU (GY-521) on the ESP-IDF i2c_master driver.
// Own driver: we need only a few registers (wake-up, ranges, 14-byte data read). The common
// community MPU6050 components use the legacy I2C driver, which cannot share the firmware
// with the i2c_master driver the DRV2605L uses.
#pragma once

#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

typedef struct {
    i2c_master_dev_handle_t dev;
} mpu6050_t;

typedef struct {
    float ax, ay, az;  // g
    float gx, gy, gz;  // deg/s
    float pitch_deg;   // from gravity; sign depends on how the board is mounted
    float roll_deg;
} mpu6050_reading_t;

esp_err_t mpu6050_init(mpu6050_t *imu, i2c_master_bus_handle_t bus, uint8_t address);
esp_err_t mpu6050_read(mpu6050_t *imu, mpu6050_reading_t *out);

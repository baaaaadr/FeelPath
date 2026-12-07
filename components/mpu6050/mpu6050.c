#include "mpu6050.h"

#include "esp_log.h"

static const char *TAG = "mpu6050";

esp_err_t mpu6050_init(mpu6050_t *imu, i2c_master_bus_handle_t bus, uint8_t address)
{
    // TODO: i2c_master_bus_add_device, check WHO_AM_I (0x75), wake up (PWR_MGMT_1 = 0x01),
    //       set the low-pass filter and the accel/gyro ranges.
    (void)imu;
    (void)bus;
    (void)address;
    ESP_LOGW(TAG, "not implemented yet");
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t mpu6050_read(mpu6050_t *imu, mpu6050_reading_t *out)
{
    // TODO: read 14 bytes from ACCEL_XOUT_H (0x3B), scale, compute pitch/roll.
    (void)imu;
    (void)out;
    return ESP_ERR_NOT_SUPPORTED;
}

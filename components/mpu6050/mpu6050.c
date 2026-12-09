#include "mpu6050.h"

#include <math.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "mpu6050";

#define I2C_TIMEOUT_MS      50

#define REG_SMPLRT_DIV      0x19
#define REG_CONFIG          0x1A
#define REG_GYRO_CONFIG     0x1B
#define REG_ACCEL_CONFIG    0x1C
#define REG_ACCEL_XOUT_H    0x3B
#define REG_PWR_MGMT_1      0x6B
#define REG_WHO_AM_I        0x75

#define PWR_RESET           0x80
#define PWR_CLK_PLL_GYRO_X  0x01  // more stable clock than the internal oscillator
#define DLPF_44HZ           0x03
#define SMPLRT_100HZ        9     // 1 kHz / (1 + 9) with the DLPF on
#define GYRO_FS_500         0x08
#define ACCEL_FS_4G         0x08

#define ACCEL_LSB_PER_G     8192.0f
#define GYRO_LSB_PER_DPS    65.5f
#define RAD_TO_DEG          57.29578f

static esp_err_t write_reg(mpu6050_t *imu, uint8_t reg, uint8_t value)
{
    const uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(imu->dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

static esp_err_t read_regs(mpu6050_t *imu, uint8_t reg, uint8_t *out, size_t len)
{
    return i2c_master_transmit_receive(imu->dev, &reg, 1, out, len, I2C_TIMEOUT_MS);
}

esp_err_t mpu6050_init(mpu6050_t *imu, i2c_master_bus_handle_t bus, uint8_t address, uint32_t scl_hz)
{
    if (i2c_master_probe(bus, address, I2C_TIMEOUT_MS) != ESP_OK) {
        ESP_LOGW(TAG, "no device at 0x%02X: check SDA/SCL wiring and power", address);
        return ESP_ERR_NOT_FOUND;
    }

    const i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = scl_hz,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_config, &imu->dev), TAG, "add device");

    ESP_RETURN_ON_ERROR(read_regs(imu, REG_WHO_AM_I, &imu->who_am_i, 1), TAG, "read WHO_AM_I");
    if (imu->who_am_i != 0x68) {
        ESP_LOGW(TAG, "WHO_AM_I is 0x%02X, not 0x68: probably a clone chip, continuing anyway",
                 imu->who_am_i);
    }

    ESP_RETURN_ON_ERROR(write_reg(imu, REG_PWR_MGMT_1, PWR_RESET), TAG, "reset");
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_RETURN_ON_ERROR(write_reg(imu, REG_PWR_MGMT_1, PWR_CLK_PLL_GYRO_X), TAG, "wake up");
    ESP_RETURN_ON_ERROR(write_reg(imu, REG_CONFIG, DLPF_44HZ), TAG, "set DLPF");
    ESP_RETURN_ON_ERROR(write_reg(imu, REG_SMPLRT_DIV, SMPLRT_100HZ), TAG, "set sample rate");
    ESP_RETURN_ON_ERROR(write_reg(imu, REG_GYRO_CONFIG, GYRO_FS_500), TAG, "set gyro range");
    ESP_RETURN_ON_ERROR(write_reg(imu, REG_ACCEL_CONFIG, ACCEL_FS_4G), TAG, "set accel range");

    ESP_LOGI(TAG, "ready (WHO_AM_I 0x%02X)", imu->who_am_i);
    return ESP_OK;
}

esp_err_t mpu6050_read(mpu6050_t *imu, mpu6050_reading_t *out)
{
    // ACCEL_X/Y/Z, TEMP, GYRO_X/Y/Z: 7 big-endian 16-bit values.
    uint8_t raw[14];
    ESP_RETURN_ON_ERROR(read_regs(imu, REG_ACCEL_XOUT_H, raw, sizeof(raw)), TAG, "read data");

    int16_t v[7];
    for (int i = 0; i < 7; i++) {
        v[i] = (int16_t)((raw[2 * i] << 8) | raw[2 * i + 1]);
    }

    out->ax = v[0] / ACCEL_LSB_PER_G;
    out->ay = v[1] / ACCEL_LSB_PER_G;
    out->az = v[2] / ACCEL_LSB_PER_G;
    out->temperature_c = v[3] / 340.0f + 36.53f;
    out->gx = v[4] / GYRO_LSB_PER_DPS;
    out->gy = v[5] / GYRO_LSB_PER_DPS;
    out->gz = v[6] / GYRO_LSB_PER_DPS;

    out->pitch_deg = atan2f(-out->ax, sqrtf(out->ay * out->ay + out->az * out->az)) * RAD_TO_DEG;
    out->roll_deg = atan2f(out->ay, out->az) * RAD_TO_DEG;
    return ESP_OK;
}

#include "drv2605l.h"

#include <math.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "drv2605l";

#define I2C_TIMEOUT_MS      50
#define I2C_RETRIES         3

// Motor characteristics (from the hardware test; see the LRA datasheet).
#define LRA_RATED_VRMS      2.0f
#define LRA_OD_VPEAK        2.8f
#define LRA_FREQ_HZ         205.0f

#define REG_STATUS          0x00
#define REG_MODE            0x01
#define REG_RTP_INPUT       0x02
#define REG_GO              0x0C
#define REG_RATED_VOLTAGE   0x16
#define REG_OD_CLAMP        0x17
#define REG_A_CAL_COMP      0x18
#define REG_A_CAL_BEMF      0x19
#define REG_FEEDBACK        0x1A
#define REG_CONTROL1        0x1B
#define REG_CONTROL3        0x1D
#define REG_CONTROL4        0x1E
#define REG_OL_LRA_PERIOD   0x20
#define REG_LRA_PERIOD      0x22

#define MODE_RTP            0x05
#define MODE_AUTO_CAL       0x07
#define MODE_DEV_RESET      0x80

#define STATUS_DIAG_RESULT  0x08
#define FEEDBACK_LRA        0x80
#define FEEDBACK_LRA_CONFIG 0xB6  // LRA, brake factor 3, loop gain 1, BEMF gain 2
#define CONTROL1_STARTUP_BOOST 0x80
#define CONTROL3_RTP_UNSIGNED  0x08
#define CONTROL3_LRA_OPEN_LOOP 0x01
#define CONTROL4_AUTO_CAL_1S   0x30
#define CHIP_ID_DRV2605L    7

#define SAMPLE_TIME_S       300e-6f  // CONTROL2 default
#define LRA_PERIOD_UNIT_S   98.46e-6f

static esp_err_t write_reg(drv2605l_t *drv, uint8_t reg, uint8_t value)
{
    const uint8_t buf[2] = {reg, value};
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < I2C_RETRIES && err != ESP_OK; i++) {
        if (i > 0) {
            vTaskDelay(pdMS_TO_TICKS(2));
        }
        err = i2c_master_transmit(drv->dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
    }
    return err;
}

static esp_err_t read_reg(drv2605l_t *drv, uint8_t reg, uint8_t *value)
{
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < I2C_RETRIES && err != ESP_OK; i++) {
        if (i > 0) {
            vTaskDelay(pdMS_TO_TICKS(2));
        }
        err = i2c_master_transmit_receive(drv->dev, &reg, 1, value, 1, I2C_TIMEOUT_MS);
    }
    return err;
}

static uint8_t clamp_reg(float v, float max)
{
    return (uint8_t)fminf(fmaxf(v, 0.0f), max);
}

// LRA settings, using the formulas from the DRV2605L datasheet.
static esp_err_t configure_lra(drv2605l_t *drv)
{
    const float rated = LRA_RATED_VRMS * sqrtf(1.0f - (4.0f * SAMPLE_TIME_S + 300e-6f) * LRA_FREQ_HZ)
                        / 20.58e-3f;
    const float od = LRA_OD_VPEAK / 21.22e-3f;
    const float drive_time = (0.5f * 1000.0f / LRA_FREQ_HZ - 0.5f) / 0.1f;  // half period
    const float ol_period = 1.0f / (LRA_FREQ_HZ * LRA_PERIOD_UNIT_S);

    ESP_RETURN_ON_ERROR(write_reg(drv, REG_FEEDBACK, FEEDBACK_LRA_CONFIG), TAG, "FEEDBACK");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_RATED_VOLTAGE, clamp_reg(rated, 255)), TAG, "RATED_VOLTAGE");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_OD_CLAMP, clamp_reg(od, 255)), TAG, "OD_CLAMP");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_CONTROL1, CONTROL1_STARTUP_BOOST | clamp_reg(drive_time, 31)),
                        TAG, "CONTROL1");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_OL_LRA_PERIOD, clamp_reg(ol_period, 127)), TAG, "OL_LRA_PERIOD");

    uint8_t ctrl3;
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_CONTROL3, &ctrl3), TAG, "read CONTROL3");
    ctrl3 = (ctrl3 & ~CONTROL3_LRA_OPEN_LOOP) | CONTROL3_RTP_UNSIGNED;  // closed loop, RTP 0-255
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_CONTROL3, ctrl3), TAG, "CONTROL3");

    if (drv->calibrated) {
        // Restore the calibration lost in a reset. FEEDBACK holds the BEMF gain in bits 0-1.
        ESP_RETURN_ON_ERROR(write_reg(drv, REG_A_CAL_COMP, drv->cal_comp), TAG, "A_CAL_COMP");
        ESP_RETURN_ON_ERROR(write_reg(drv, REG_A_CAL_BEMF, drv->cal_bemf), TAG, "A_CAL_BEMF");
        ESP_RETURN_ON_ERROR(write_reg(drv, REG_FEEDBACK, (FEEDBACK_LRA_CONFIG & ~0x03) | drv->cal_bemf_gain),
                            TAG, "FEEDBACK gain");
    }
    return ESP_OK;
}

static esp_err_t enter_rtp(drv2605l_t *drv)
{
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_RTP_INPUT, 0), TAG, "RTP_INPUT");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_MODE, MODE_RTP), TAG, "MODE");  // also leaves standby
    drv->last_level = 0;
    return ESP_OK;
}

// After a reset the chip is back in ERM mode (LRA bit cleared) and in standby.
static esp_err_t recover_if_reset(drv2605l_t *drv)
{
    uint8_t fb;
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_FEEDBACK, &fb), TAG, "read FEEDBACK");
    if (fb & FEEDBACK_LRA) {
        return ESP_OK;
    }
    drv->reset_count++;
    ESP_LOGW(TAG, "chip reset itself (#%lu, supply dip when the motor started): restoring",
             (unsigned long)drv->reset_count);
    ESP_RETURN_ON_ERROR(configure_lra(drv), TAG, "reconfigure");
    return enter_rtp(drv);
}

static esp_err_t wait_go_clear(drv2605l_t *drv, int timeout_ms)
{
    for (int t = 0; t < timeout_ms; t += 10) {
        vTaskDelay(pdMS_TO_TICKS(10));
        uint8_t go;
        if (read_reg(drv, REG_GO, &go) == ESP_OK && !(go & 0x01)) {
            return ESP_OK;
        }
    }
    write_reg(drv, REG_GO, 0x00);  // stop whatever is stuck
    return ESP_ERR_TIMEOUT;
}

esp_err_t drv2605l_calibrate(drv2605l_t *drv)
{
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_MODE, MODE_AUTO_CAL), TAG, "MODE auto-cal");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_CONTROL4, CONTROL4_AUTO_CAL_1S), TAG, "CONTROL4");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_GO, 0x01), TAG, "GO");
    ESP_RETURN_ON_ERROR(wait_go_clear(drv, 3000), TAG, "calibration did not finish");

    uint8_t fb;
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_FEEDBACK, &fb), TAG, "read FEEDBACK");
    if (!(fb & FEEDBACK_LRA)) {
        drv->reset_count++;
        ESP_LOGW(TAG, "chip reset during calibration (supply dip)");
        configure_lra(drv);
        return ESP_FAIL;
    }

    uint8_t status, period;
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_STATUS, &status), TAG, "read STATUS");
    if (status & STATUS_DIAG_RESULT) {
        ESP_LOGW(TAG, "calibration failed: check the motor wires, voltage and frequency settings");
        return ESP_FAIL;
    }
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_A_CAL_COMP, &drv->cal_comp), TAG, "read A_CAL_COMP");
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_A_CAL_BEMF, &drv->cal_bemf), TAG, "read A_CAL_BEMF");
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_LRA_PERIOD, &period), TAG, "read LRA_PERIOD");
    drv->cal_bemf_gain = fb & 0x03;
    drv->calibrated = true;

    ESP_LOGI(TAG, "calibrated: resonance %.0f Hz (nominal %.0f), COMP 0x%02X, BEMF 0x%02X, gain %u",
             period ? 1.0f / (period * LRA_PERIOD_UNIT_S) : 0.0f, LRA_FREQ_HZ,
             drv->cal_comp, drv->cal_bemf, drv->cal_bemf_gain);
    return ESP_OK;
}

esp_err_t drv2605l_init(drv2605l_t *drv, i2c_master_bus_handle_t bus, uint8_t address, uint32_t scl_hz)
{
    *drv = (drv2605l_t){0};

    // The chip may not answer right after power-up: retry for ~200 ms.
    esp_err_t probe = ESP_FAIL;
    for (int i = 0; i < 20 && probe != ESP_OK; i++) {
        probe = i2c_master_probe(bus, address, I2C_TIMEOUT_MS);
        if (probe != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    if (probe != ESP_OK) {
        ESP_LOGW(TAG, "no device at 0x%02X: check SDA/SCL wiring and power", address);
        return ESP_ERR_NOT_FOUND;
    }

    const i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = scl_hz,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_config, &drv->dev), TAG, "add device");

    // Software reset, then wait until the reset bit clears.
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_MODE, MODE_DEV_RESET), TAG, "reset");
    uint8_t mode = MODE_DEV_RESET;
    for (int i = 0; i < 20 && (mode & MODE_DEV_RESET); i++) {
        vTaskDelay(pdMS_TO_TICKS(5));
        ESP_RETURN_ON_ERROR(read_reg(drv, REG_MODE, &mode), TAG, "read MODE");
    }

    uint8_t status;
    ESP_RETURN_ON_ERROR(read_reg(drv, REG_STATUS, &status), TAG, "read STATUS");
    if ((status >> 5) != CHIP_ID_DRV2605L) {
        ESP_LOGW(TAG, "chip ID %u, expected %u (DRV2605L): continuing anyway", status >> 5, CHIP_ID_DRV2605L);
    }

    ESP_RETURN_ON_ERROR(configure_lra(drv), TAG, "configure");
    if (drv2605l_calibrate(drv) != ESP_OK) {
        ESP_LOGW(TAG, "continuing without calibration (vibration may be weaker)");
    }
    ESP_RETURN_ON_ERROR(enter_rtp(drv), TAG, "enter RTP");
    return ESP_OK;
}

esp_err_t drv2605l_set_level(drv2605l_t *drv, uint8_t level)
{
    // A reset happens when the motor starts, so check before each change.
    ESP_RETURN_ON_ERROR(recover_if_reset(drv), TAG, "reset check");
    ESP_RETURN_ON_ERROR(write_reg(drv, REG_RTP_INPUT, level), TAG, "RTP_INPUT");
    drv->last_level = level;
    return ESP_OK;
}

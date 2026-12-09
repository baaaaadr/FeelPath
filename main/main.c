// FeelPath smart cane firmware.
//
// Start-up: create the two I2C buses, initialise every component (a missing one is logged and
// skipped), then run the sensing loop:
//
//   sensing task (20 Hz): read LiDAR and ultrasonic -> detection_update() -> one vibration
//                         level per motor (LiDAR motor, ultrasonic motor)
//   tfluna task:          parses LiDAR frames as they arrive (inside tfluna)
//   jsn_sr04t task:       pings the ultrasonic sensor at 10 Hz (inside jsn_sr04t)
//
// The IMU is read and logged, but not used by the detection yet.

#include <stdbool.h>

#include "board_config.h"
#include "detection.h"
#include "driver/i2c_master.h"
#include "drv2605l.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "haptics.h"
#include "jsn_sr04t.h"
#include "mpu6050.h"
#include "tfluna.h"

static const char *TAG = "feelpath";

#define SENSING_PERIOD_MS 50  // 20 Hz
#define LOG_EVERY_N_FRAMES 10 // readings logged at 2 Hz

static i2c_master_bus_handle_t s_i2c0;
static i2c_master_bus_handle_t s_i2c1;

static mpu6050_t s_imu;
static drv2605l_t s_motors[2];  // [0] = DRV2605L #1 (bus 0), [1] = DRV2605L #2 (bus 1)

static bool s_lidar_ok;
static bool s_sonar_ok;
static bool s_imu_ok;

static esp_err_t init_i2c_bus(int port, gpio_num_t sda, gpio_num_t scl, i2c_master_bus_handle_t *out)
{
    const i2c_master_bus_config_t config = {
        .i2c_port = port,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,  // in addition to the external 2 kOhm pull-ups
    };
    return i2c_new_master_bus(&config, out);
}

static void init_hardware(void)
{
    ESP_ERROR_CHECK(init_i2c_bus(BOARD_I2C0_PORT, BOARD_I2C0_SDA, BOARD_I2C0_SCL, &s_i2c0));
    ESP_ERROR_CHECK(init_i2c_bus(BOARD_I2C1_PORT, BOARD_I2C1_SDA, BOARD_I2C1_SCL, &s_i2c1));

    const tfluna_config_t lidar = {
        .uart = BOARD_LIDAR_UART,
        .tx_pin = BOARD_LIDAR_TX,
        .rx_pin = BOARD_LIDAR_RX,
        .baud = BOARD_LIDAR_BAUD,
    };
    s_lidar_ok = tfluna_init(&lidar) == ESP_OK;

    const jsn_sr04t_config_t sonar = {
        .trig_pin = BOARD_SONAR_TRIG,
        .echo_pin = BOARD_SONAR_ECHO,
    };
    s_sonar_ok = jsn_sr04t_init(&sonar) == ESP_OK;

    s_imu_ok = mpu6050_init(&s_imu, s_i2c0, BOARD_MPU6050_ADDR, BOARD_I2C_FREQ_HZ) == ESP_OK;

    // Each motor buzzes ~1 s during its calibration.
    bool motor_ok[2];
    motor_ok[0] = drv2605l_init(&s_motors[0], s_i2c0, BOARD_DRV2605L_ADDR, BOARD_I2C_FREQ_HZ) == ESP_OK;
    motor_ok[1] = drv2605l_init(&s_motors[1], s_i2c1, BOARD_DRV2605L_ADDR, BOARD_I2C_FREQ_HZ) == ESP_OK;

    const int lidar_m = BOARD_LIDAR_MOTOR - 1;
    const int sonar_m = BOARD_SONAR_MOTOR - 1;
    haptics_init(motor_ok[lidar_m] ? &s_motors[lidar_m] : NULL,
                 motor_ok[sonar_m] ? &s_motors[sonar_m] : NULL);

    ESP_LOGI(TAG, "LiDAR %s | sonar %s | IMU %s | LiDAR motor (#%d) %s | sonar motor (#%d) %s",
             s_lidar_ok ? "OK" : "--", s_sonar_ok ? "OK" : "--", s_imu_ok ? "OK" : "--",
             BOARD_LIDAR_MOTOR, motor_ok[lidar_m] ? "OK" : "--",
             BOARD_SONAR_MOTOR, motor_ok[sonar_m] ? "OK" : "--");
}

static void log_readings(esp_err_t lidar_err, const tfluna_reading_t *lidar,
                         esp_err_t sonar_err, const jsn_sr04t_reading_t *sonar,
                         bool imu_ok, const mpu6050_reading_t *imu, detection_output_t out)
{
    if (lidar_err == ESP_OK) {
        ESP_LOGI(TAG, "lidar %4u cm  amp %5u%s  -> motor %3u", lidar->distance_cm, lidar->amplitude,
                 lidar->reliable ? "" : " (weak signal)", out.lidar_level);
    } else {
        tfluna_stats_t stats;
        tfluna_get_stats(&stats);
        ESP_LOGI(TAG, "lidar: no data (%lu frames, %lu checksum errors so far)",
                 (unsigned long)stats.frames, (unsigned long)stats.checksum_errors);
    }

    if (sonar_err == ESP_OK) {
        ESP_LOGI(TAG, "sonar %5.1f cm (raw %5.1f)  -> motor %3u", sonar->distance_cm, sonar->raw_cm,
                 out.sonar_level);
    } else if (sonar_err == ESP_ERR_NOT_FOUND) {
        ESP_LOGI(TAG, "sonar: nothing in range (25-450 cm)  -> motor %3u", out.sonar_level);
    } else {
        jsn_sr04t_stats_t stats;
        jsn_sr04t_get_stats(&stats);
        ESP_LOGI(TAG, "sonar: no echo (%lu of %lu pings without echo)",
                 (unsigned long)stats.no_echo, (unsigned long)stats.measurements);
    }

    if (imu_ok) {
        ESP_LOGI(TAG, "imu   pitch %6.1f  roll %6.1f deg | acc %5.2f %5.2f %5.2f g | "
                      "gyro %6.1f %6.1f %6.1f dps",
                 imu->pitch_deg, imu->roll_deg, imu->ax, imu->ay, imu->az, imu->gx, imu->gy, imu->gz);
    } else {
        ESP_LOGI(TAG, "imu: no data");
    }
}

static void sensing_task(void *arg)
{
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    int log_tick = 0;

    while (true) {
        detection_input_t in = {.timestamp_us = esp_timer_get_time()};

        tfluna_reading_t lidar;
        const esp_err_t lidar_err = s_lidar_ok ? tfluna_read(&lidar) : ESP_ERR_INVALID_STATE;
        if (lidar_err == ESP_OK && lidar.reliable) {
            in.lidar_valid = true;
            in.lidar_cm = lidar.distance_cm;
        }

        jsn_sr04t_reading_t sonar;
        const esp_err_t sonar_err = s_sonar_ok ? jsn_sr04t_read(&sonar) : ESP_ERR_INVALID_STATE;
        if (sonar_err == ESP_OK) {
            in.sonar_state = SONAR_DISTANCE;
            in.sonar_cm = sonar.distance_cm;
        } else if (sonar_err == ESP_ERR_NOT_FOUND) {
            in.sonar_state = SONAR_NOTHING_IN_RANGE;
        }

        mpu6050_reading_t imu;
        const bool imu_ok = s_imu_ok && mpu6050_read(&s_imu, &imu) == ESP_OK;

        const detection_output_t out = detection_update(&in);
        haptics_set_levels(out.lidar_level, out.sonar_level);

        if (++log_tick >= LOG_EVERY_N_FRAMES) {
            log_tick = 0;
            log_readings(lidar_err, &lidar, sonar_err, &sonar, imu_ok, &imu, out);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SENSING_PERIOD_MS));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "FeelPath starting");

    init_hardware();

    const detection_config_t config = DETECTION_CONFIG_DEFAULT;
    detection_init(&config);

    xTaskCreate(sensing_task, "sensing", 4096, NULL, 5, NULL);
}

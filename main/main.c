// FeelPath smart cane firmware.
//
// Start-up: create the two I2C buses, initialise every component (a missing one is logged and
// skipped), then run the sensing loop:
//
//   sensing task (20 Hz): read LiDAR, ultrasonic, IMU -> detection_update() -> haptics_set_cue()
//   haptics task:         plays the current cue's pattern on both motors (inside haptics)
//   tfluna task:          parses LiDAR frames as they arrive (inside tfluna)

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
static drv2605l_t s_motor_a;
static drv2605l_t s_motor_b;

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
        .flags.enable_internal_pullup = true,  // the breakout boards also have their own pull-ups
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
    const bool motor_a_ok =
        drv2605l_init(&s_motor_a, s_i2c0, BOARD_DRV2605L_ADDR, BOARD_I2C_FREQ_HZ) == ESP_OK;
    const bool motor_b_ok =
        drv2605l_init(&s_motor_b, s_i2c1, BOARD_DRV2605L_ADDR, BOARD_I2C_FREQ_HZ) == ESP_OK;
    haptics_init(motor_a_ok ? &s_motor_a : NULL, motor_b_ok ? &s_motor_b : NULL);

    ESP_LOGI(TAG, "LiDAR %s | sonar %s | IMU %s | motor A %s | motor B %s",
             s_lidar_ok ? "OK" : "--", s_sonar_ok ? "OK" : "--", s_imu_ok ? "OK" : "--",
             motor_a_ok ? "OK" : "--", motor_b_ok ? "OK" : "--");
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
            in.sonar_valid = true;
            in.sonar_cm = sonar.distance_cm;
        }

        mpu6050_reading_t imu;
        if (s_imu_ok && mpu6050_read(&s_imu, &imu) == ESP_OK) {
            in.imu_valid = true;
            in.pitch_deg = imu.pitch_deg;
        }

        if (++log_tick >= LOG_EVERY_N_FRAMES) {
            log_tick = 0;
            if (lidar_err == ESP_OK) {
                ESP_LOGI(TAG, "lidar %4u cm  amp %5u  %.1f C%s", lidar.distance_cm, lidar.amplitude,
                         lidar.temperature_c, lidar.reliable ? "" : "  (weak signal)");
            } else {
                tfluna_stats_t stats;
                tfluna_get_stats(&stats);
                ESP_LOGI(TAG, "lidar: no data (%lu frames, %lu checksum errors so far)",
                         (unsigned long)stats.frames, (unsigned long)stats.checksum_errors);
            }
            if (sonar_err == ESP_OK) {
                ESP_LOGI(TAG, "sonar %5.1f cm  (raw %5.1f)", sonar.distance_cm, sonar.raw_cm);
            } else if (sonar_err == ESP_ERR_NOT_FOUND) {
                ESP_LOGI(TAG, "sonar: nothing in range (25-450 cm)");
            } else {
                jsn_sr04t_stats_t stats;
                jsn_sr04t_get_stats(&stats);
                ESP_LOGI(TAG, "sonar: no echo (%lu of %lu pings without echo)",
                         (unsigned long)stats.no_echo, (unsigned long)stats.measurements);
            }
            if (in.imu_valid) {
                ESP_LOGI(TAG, "imu   pitch %6.1f  roll %6.1f deg | acc %5.2f %5.2f %5.2f g | "
                              "gyro %6.1f %6.1f %6.1f dps",
                         imu.pitch_deg, imu.roll_deg, imu.ax, imu.ay, imu.az, imu.gx, imu.gy, imu.gz);
            } else {
                ESP_LOGI(TAG, "imu: no data");
            }
        }

        haptics_set_cue(detection_update(&in));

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

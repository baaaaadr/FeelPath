// JSN-SR04T waterproof ultrasonic sensor (trigger/echo mode).
// Own driver: a trigger pulse and an echo-width measurement, no library needed.
//
// One measurement can wait up to 60 ms for its echo, longer than the 50 ms sensing loop, so
// the driver measures in its own task (10 Hz) and jsn_sr04t_read() returns the latest result
// without blocking. Based on the hardware test (tests/hardware/main/test_sonar.c):
//  - echo pulse timed by a GPIO interrupt on both edges
//  - usable range 25-450 cm: below 25 cm the single transducer is still ringing (dead zone);
//    with nothing in front the echo pulse is long (~38 ms) and falls beyond 450 cm
//  - 3-sample median removes isolated stray echoes (the beam is wide)
#pragma once

#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

typedef struct {
    gpio_num_t trig_pin;
    gpio_num_t echo_pin;  // through the 5 V -> 3.3 V divider
} jsn_sr04t_config_t;

typedef enum {
    JSN_SR04T_OK = 0,          // distance_cm is valid
    JSN_SR04T_OUT_OF_RANGE,    // echo outside 25-450 cm: nothing in front, or in the dead zone
    JSN_SR04T_NO_ECHO,         // no echo at all: wiring or power problem
} jsn_sr04t_status_t;

typedef struct {
    jsn_sr04t_status_t status;
    float distance_cm;  // median of the last 3 valid measurements
    float raw_cm;       // latest measurement alone
    int64_t timestamp_us;
} jsn_sr04t_reading_t;

typedef struct {
    uint32_t measurements;
    uint32_t out_of_range;
    uint32_t no_echo;
} jsn_sr04t_stats_t;

// Sets up the pins and the interrupt, then starts the measuring task.
esp_err_t jsn_sr04t_init(const jsn_sr04t_config_t *config);

// Latest result. Returns ESP_OK with a valid distance, ESP_ERR_NOT_FOUND when nothing is in
// range, ESP_ERR_TIMEOUT when there is no echo or no recent measurement.
// *out is filled in every case except ESP_ERR_INVALID_STATE (not initialised).
esp_err_t jsn_sr04t_read(jsn_sr04t_reading_t *out);

void jsn_sr04t_get_stats(jsn_sr04t_stats_t *out);

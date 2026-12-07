// JSN-SR04T waterproof ultrasonic sensor (trigger/echo mode).
// Own driver: a trigger pulse and an echo-width measurement, no library needed.
// Usable range is about 25-450 cm; the single transducer is deaf while it is still ringing.
#pragma once

#include "driver/gpio.h"
#include "esp_err.h"

typedef struct {
    gpio_num_t trig_pin;
    gpio_num_t echo_pin;  // through a 5 V -> 3.3 V divider
} jsn_sr04t_config_t;

esp_err_t jsn_sr04t_init(const jsn_sr04t_config_t *config);

// Fires one ping and waits for its echo (up to ~30 ms).
// ESP_ERR_TIMEOUT when nothing is in range.
esp_err_t jsn_sr04t_measure_cm(int *distance_cm);

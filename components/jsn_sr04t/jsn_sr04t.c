#include "jsn_sr04t.h"

#include "esp_log.h"

static const char *TAG = "jsn_sr04t";

esp_err_t jsn_sr04t_init(const jsn_sr04t_config_t *config)
{
    // TODO: TRIG as output, ECHO as input with an any-edge interrupt that timestamps
    //       the echo pulse with esp_timer_get_time().
    (void)config;
    ESP_LOGW(TAG, "not implemented yet");
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t jsn_sr04t_measure_cm(int *distance_cm)
{
    // TODO: 20 us trigger pulse, wait for the echo, distance = pulse_us / 58.
    (void)distance_cm;
    return ESP_ERR_NOT_SUPPORTED;
}

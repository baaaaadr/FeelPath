#include "tfluna.h"

#include "esp_log.h"

static const char *TAG = "tfluna";

esp_err_t tfluna_init(const tfluna_config_t *config)
{
    // TODO: uart_driver_install, uart_param_config, uart_set_pin; start a reader task
    //       that parses frames into the latest reading.
    (void)config;
    ESP_LOGW(TAG, "not implemented yet");
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t tfluna_read(tfluna_reading_t *out)
{
    (void)out;
    return ESP_ERR_NOT_SUPPORTED;
}

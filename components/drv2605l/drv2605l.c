#include "drv2605l.h"

#include "esp_log.h"

static const char *TAG = "drv2605l";

esp_err_t drv2605l_init(drv2605l_t *drv, i2c_master_bus_handle_t bus, uint8_t address)
{
    // TODO: i2c_master_bus_add_device, leave standby, select LRA mode (FEEDBACK register),
    //       set rated/overdrive voltage, switch to real-time playback mode.
    (void)drv;
    (void)bus;
    (void)address;
    ESP_LOGW(TAG, "not implemented yet");
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t drv2605l_calibrate(drv2605l_t *drv)
{
    (void)drv;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t drv2605l_set_level(drv2605l_t *drv, uint8_t level)
{
    // TODO: write level to the RTP_INPUT register (0x02).
    (void)drv;
    (void)level;
    return ESP_ERR_NOT_SUPPORTED;
}

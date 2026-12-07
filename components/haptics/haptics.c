#include "haptics.h"

#include "esp_log.h"
#include "haptic_patterns.h"

static const char *TAG = "haptics";

static drv2605l_t *s_motors[2];
static volatile cue_t s_cue = CUE_CLEAR;

esp_err_t haptics_init(drv2605l_t *motor_a, drv2605l_t *motor_b)
{
    s_motors[0] = motor_a;
    s_motors[1] = motor_b;
    // TODO: start the player task: every ~5 ms, find the pulse active at the current point in
    //       haptic_pattern_for(s_cue) and call drv2605l_set_level() on both motors when the
    //       level changes. Restart the pattern from t = 0 when the cue changes.
    ESP_LOGW(TAG, "player not implemented yet");
    return ESP_ERR_NOT_SUPPORTED;
}

void haptics_set_cue(cue_t cue)
{
    if (cue != s_cue) {
        ESP_LOGI(TAG, "cue: %s", cue_name(cue));
        s_cue = cue;
    }
}

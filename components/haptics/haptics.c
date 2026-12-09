#include "haptics.h"

#include <stdbool.h>
#include <stdlib.h>

#include "esp_log.h"

static const char *TAG = "haptics";

#define LEVEL_DEADBAND 4  // ignore changes smaller than this (out of 255)

typedef struct {
    drv2605l_t *drv;
    int level;  // last level sent, -1 = none yet
} motor_t;

static motor_t s_motors[2];

void haptics_init(drv2605l_t *lidar_motor, drv2605l_t *sonar_motor)
{
    s_motors[0] = (motor_t){.drv = lidar_motor, .level = -1};
    s_motors[1] = (motor_t){.drv = sonar_motor, .level = -1};
}

static void set_motor(motor_t *m, uint8_t level)
{
    if (!m->drv) {
        return;
    }
    const bool on_off_change = (m->level <= 0) != (level == 0);
    if (m->level >= 0 && !on_off_change && abs(level - m->level) < LEVEL_DEADBAND) {
        return;
    }
    if (drv2605l_set_level(m->drv, level) == ESP_OK) {
        m->level = level;
    } else {
        ESP_LOGW(TAG, "failed to set motor level");
    }
}

void haptics_set_levels(uint8_t lidar_level, uint8_t sonar_level)
{
    set_motor(&s_motors[0], lidar_level);
    set_motor(&s_motors[1], sonar_level);
}

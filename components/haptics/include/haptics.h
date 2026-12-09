// Vibration output: one motor follows the LiDAR, the other the ultrasonic sensor.
#pragma once

#include <stdint.h>

#include "drv2605l.h"
#include "esp_err.h"

// Either motor may be NULL if its driver failed to initialise; the other one still works.
void haptics_init(drv2605l_t *lidar_motor, drv2605l_t *sonar_motor);

// Sets each motor's strength, 0 (off) - 255 (full). Small changes are ignored to avoid
// needless I2C traffic; switching on or off always goes through.
void haptics_set_levels(uint8_t lidar_level, uint8_t sonar_level);

// Plays the current cue's pattern on the two LRA motors, from its own FreeRTOS task.
#pragma once

#include "detection.h"
#include "drv2605l.h"
#include "esp_err.h"

// Either driver may be NULL if it failed to initialise; the other one still plays.
esp_err_t haptics_init(drv2605l_t *motor_a, drv2605l_t *motor_b);

// Switches cue. A change interrupts the current pattern immediately.
void haptics_set_cue(cue_t cue);

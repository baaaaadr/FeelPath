#include "detection.h"

static detection_config_t s_config = DETECTION_CONFIG_DEFAULT;

void detection_init(const detection_config_t *config)
{
    if (config) {
        s_config = *config;
    }
}

cue_t detection_update(const detection_input_t *input)
{
    // TODO:
    //  - expected floor distance for the LiDAR from the cane pitch and mounting height
    //  - LiDAR much shorter than expected  -> obstacle / very close
    //  - LiDAR much longer than expected   -> drop-off (ignore while the cane is lifted/swinging)
    //  - ultrasonic hit within range       -> head height
    //  - hysteresis on distance cues, debouncing on drop-off and head height
    (void)input;
    (void)s_config;
    return CUE_CLEAR;
}

const char *cue_name(cue_t cue)
{
    switch (cue) {
    case CUE_CLEAR: return "clear";
    case CUE_OBSTACLE: return "obstacle ahead";
    case CUE_STAIRS_DOWN: return "stairs down";
    case CUE_HEAD_HEIGHT: return "head height";
    case CUE_VERY_CLOSE: return "very close";
    default: return "?";
    }
}

#include "detection.h"

static detection_config_t s_config = DETECTION_CONFIG_DEFAULT;

// Last valid sonar reading, for the dead-zone hold.
static bool s_sonar_seen;
static float s_sonar_last_cm;
static int64_t s_sonar_last_us;

void detection_init(const detection_config_t *config)
{
    if (config) {
        s_config = *config;
    }
    s_sonar_seen = false;
}

uint8_t detection_level_for_distance(const detection_range_t *range, float distance_cm)
{
    if (distance_cm > range->far_cm) {
        return 0;
    }
    if (distance_cm <= range->near_cm) {
        return 255;
    }
    // Linear from min_level at far_cm to 255 at near_cm.
    const float closeness = (range->far_cm - distance_cm) / (range->far_cm - range->near_cm);
    const float level = range->min_level + closeness * (255 - range->min_level);
    return (uint8_t)(level + 0.5f);
}

static uint8_t sonar_level(const detection_input_t *in)
{
    switch (in->sonar_state) {
    case SONAR_DISTANCE:
        s_sonar_seen = true;
        s_sonar_last_cm = in->sonar_cm;
        s_sonar_last_us = in->timestamp_us;
        return detection_level_for_distance(&s_config.sonar, in->sonar_cm);

    case SONAR_NOTHING_IN_RANGE:
        // Was the obstacle about to enter the dead zone? Then keep warning for a while.
        if (s_sonar_seen && s_sonar_last_cm <= s_config.sonar_hold_cm &&
            in->timestamp_us - s_sonar_last_us <= (int64_t)s_config.sonar_hold_ms * 1000) {
            return 255;
        }
        return 0;

    default:
        return 0;
    }
}

detection_output_t detection_update(const detection_input_t *in)
{
    detection_output_t out = {0};
    if (in->lidar_valid) {
        out.lidar_level = detection_level_for_distance(&s_config.lidar, in->lidar_cm);
    }
    out.sonar_level = sonar_level(in);
    return out;
}

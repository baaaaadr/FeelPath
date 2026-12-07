// Hazard detection: turns one frame of sensor readings into the cue to play.
// Hardware-independent on purpose (no ESP-IDF drivers here), so it can be tested on its own,
// like FeelPathCore in the iOS prototype (SceneAnalyzer + AlertDecider).
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Ordered by urgency: when several apply, the highest value wins.
typedef enum {
    CUE_CLEAR = 0,
    CUE_OBSTACLE,     // obstacle in the path
    CUE_STAIRS_DOWN,  // drop-off ahead (stairs, kerb, hole)
    CUE_HEAD_HEIGHT,  // overhanging obstacle (ultrasonic)
    CUE_VERY_CLOSE,   // obstacle imminent
} cue_t;

typedef struct {
    bool lidar_valid;
    float lidar_cm;      // TF-Luna, aimed down ~1.5 m ahead
    bool sonar_valid;
    float sonar_cm;      // JSN-SR04T, aimed ~45 deg up
    bool imu_valid;
    float pitch_deg;     // cane tilt
    int64_t timestamp_us;
} detection_input_t;

typedef struct {
    float user_height_cm;      // overhangs above this are ignored
    float obstacle_cm;         // obstacle cue threshold
    float very_close_cm;       // very-close cue threshold
    float drop_threshold_cm;   // floor lower than expected by this much = drop-off
} detection_config_t;

#define DETECTION_CONFIG_DEFAULT { \
    .user_height_cm = 175.0f,      \
    .obstacle_cm = 200.0f,         \
    .very_close_cm = 80.0f,        \
    .drop_threshold_cm = 14.0f,    \
}

void detection_init(const detection_config_t *config);

// Call once per sensor frame; returns the cue to play now (with hysteresis and debouncing).
cue_t detection_update(const detection_input_t *input);

const char *cue_name(cue_t cue);

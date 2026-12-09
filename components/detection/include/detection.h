// Obstacle detection: turns one frame of sensor readings into a vibration level per motor.
// One motor follows the LiDAR (aimed at the floor ahead), the other follows the ultrasonic
// sensor (aimed up). The closer the obstacle, the stronger that motor vibrates.
//
// Hardware-independent on purpose (no ESP-IDF code here), so it is tested on a PC:
// see tests/detection.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float far_cm;      // vibration starts below this distance
    float near_cm;     // full strength at or below this distance
    uint8_t min_level; // level at far_cm: the weakest vibration that can still be felt
} detection_range_t;

typedef struct {
    // The LiDAR's normal reading is the floor ahead, so far_cm must stay below that distance,
    // or the floor itself counts as an obstacle. Set it once the sensor's mounting is fixed.
    detection_range_t lidar;
    detection_range_t sonar;
    // The ultrasonic sensor cannot measure below ~25 cm: an obstacle that gets that close shows
    // up as "nothing in range". If the last valid reading was within sonar_hold_cm, the motor
    // keeps full strength for up to sonar_hold_ms instead of going silent.
    float sonar_hold_cm;
    uint32_t sonar_hold_ms;
} detection_config_t;

// Provisional values, to tune with real measurements.
#define DETECTION_CONFIG_DEFAULT {                                       \
    .lidar = {.far_cm = 120.0f, .near_cm = 30.0f, .min_level = 70},      \
    .sonar = {.far_cm = 150.0f, .near_cm = 30.0f, .min_level = 70},      \
    .sonar_hold_cm = 40.0f,                                              \
    .sonar_hold_ms = 1000,                                               \
}

typedef enum {
    SONAR_NO_DATA = 0,     // no reading (sensor missing, wiring)
    SONAR_DISTANCE,        // valid distance in sonar_cm
    SONAR_NOTHING_IN_RANGE // nothing between 25 and 450 cm (or closer than 25 cm)
} sonar_state_t;

typedef struct {
    int64_t timestamp_us;
    bool lidar_valid;
    float lidar_cm;
    sonar_state_t sonar_state;
    float sonar_cm;
} detection_input_t;

typedef struct {
    uint8_t lidar_level;  // 0 (off) - 255 (full), for the LiDAR motor
    uint8_t sonar_level;  // same, for the ultrasonic motor
} detection_output_t;

void detection_init(const detection_config_t *config);
detection_output_t detection_update(const detection_input_t *input);

// Distance -> level for one range: 0 beyond far_cm, min_level at far_cm, 255 at near_cm.
uint8_t detection_level_for_distance(const detection_range_t *range, float distance_cm);

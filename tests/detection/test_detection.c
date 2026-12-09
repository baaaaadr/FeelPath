// PC tests for components/detection (no ESP32 needed). Build and run from the repo root:
//
//   gcc -std=c11 -Wall -Wextra -Icomponents/detection/include tests/detection/test_detection.c components/detection/detection.c -o build/test_detection.exe
//   build/test_detection.exe

#include <stdio.h>

#include "detection.h"

static int s_failures;
static int s_checks;

#define CHECK(cond, ...)                                       \
    do {                                                       \
        s_checks++;                                            \
        if (!(cond)) {                                         \
            s_failures++;                                      \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);        \
            printf(__VA_ARGS__);                               \
            printf("\n");                                      \
        }                                                      \
    } while (0)

static const detection_config_t CONFIG = DETECTION_CONFIG_DEFAULT;

static detection_input_t lidar_at(float cm)
{
    return (detection_input_t){.lidar_valid = true, .lidar_cm = cm};
}

static detection_input_t sonar(int64_t t_ms, sonar_state_t state, float cm)
{
    return (detection_input_t){.timestamp_us = t_ms * 1000, .sonar_state = state, .sonar_cm = cm};
}

static void test_level_mapping(void)
{
    const detection_range_t r = {.far_cm = 120, .near_cm = 30, .min_level = 70};

    CHECK(detection_level_for_distance(&r, 300) == 0, "far away is silent");
    CHECK(detection_level_for_distance(&r, 120.1f) == 0, "just beyond far_cm is silent");
    CHECK(detection_level_for_distance(&r, 120) == 70, "far_cm gives min_level");
    CHECK(detection_level_for_distance(&r, 30) == 255, "near_cm gives full strength");
    CHECK(detection_level_for_distance(&r, 10) == 255, "closer than near_cm stays full");

    const uint8_t mid = detection_level_for_distance(&r, 75);  // halfway: 70 + 0.5 * 185
    CHECK(mid == 163, "halfway level is %u, expected 163", mid);

    uint8_t prev = 0;
    for (int cm = 130; cm >= 20; cm -= 5) {
        const uint8_t level = detection_level_for_distance(&r, (float)cm);
        CHECK(level >= prev, "level must not drop as the obstacle gets closer (%d cm)", cm);
        prev = level;
    }
}

static void test_lidar(void)
{
    detection_init(&CONFIG);

    detection_input_t in = lidar_at(200);
    CHECK(detection_update(&in).lidar_level == 0, "floor-range reading is silent");

    in = lidar_at(60);
    CHECK(detection_update(&in).lidar_level > 0, "obstacle at 60 cm vibrates");

    in = (detection_input_t){.lidar_valid = false, .lidar_cm = 40};
    CHECK(detection_update(&in).lidar_level == 0, "invalid LiDAR reading is silent");
}

static void test_sonar(void)
{
    detection_init(&CONFIG);

    detection_input_t in = sonar(0, SONAR_NO_DATA, 0);
    CHECK(detection_update(&in).sonar_level == 0, "no sonar data is silent");

    in = sonar(0, SONAR_NOTHING_IN_RANGE, 0);
    CHECK(detection_update(&in).sonar_level == 0, "nothing in range, no history: silent");

    in = sonar(100, SONAR_DISTANCE, 100);
    const uint8_t at_100 = detection_update(&in).sonar_level;
    CHECK(at_100 > 0 && at_100 < 255, "obstacle at 100 cm gives a partial level (%u)", at_100);

    in = sonar(200, SONAR_NOTHING_IN_RANGE, 0);
    CHECK(detection_update(&in).sonar_level == 0, "far obstacle disappearing: silent (no hold)");
}

static void test_sonar_dead_zone_hold(void)
{
    detection_init(&CONFIG);

    // Obstacle approaches, then enters the dead zone (< 25 cm reads as nothing in range).
    detection_input_t in = sonar(0, SONAR_DISTANCE, 35);
    const uint8_t at_35 = detection_update(&in).sonar_level;
    CHECK(at_35 > 200 && at_35 < 255, "35 cm is strong, just under full (%u)", at_35);

    in = sonar(500, SONAR_NOTHING_IN_RANGE, 0);
    CHECK(detection_update(&in).sonar_level == 255, "dead zone right after a close reading holds");

    in = sonar(1000, SONAR_NOTHING_IN_RANGE, 0);
    CHECK(detection_update(&in).sonar_level == 255, "hold lasts up to sonar_hold_ms");

    in = sonar(1100, SONAR_NOTHING_IN_RANGE, 0);
    CHECK(detection_update(&in).sonar_level == 0, "hold ends after sonar_hold_ms");
}

int main(void)
{
    test_level_mapping();
    test_lidar();
    test_sonar();
    test_sonar_dead_zone_hold();

    printf("%d checks, %d failed\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}

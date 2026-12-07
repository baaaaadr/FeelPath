#include "haptic_patterns.h"

#include <stddef.h>

// Levels are the iOS intensities (0-1) scaled to 0-127. Tune on the real motors.
static const haptic_pulse_t OBSTACLE_PULSES[] = {
    {0, 120, 95}, {250, 120, 95},
};
static const haptic_pulse_t VERY_CLOSE_PULSES[] = {
    {0, 50, 127}, {100, 50, 127}, {200, 50, 127}, {300, 50, 127}, {400, 50, 127}, {500, 50, 127},
};
static const haptic_pulse_t STAIRS_DOWN_PULSES[] = {
    {0, 700, 114},
};
static const haptic_pulse_t HEAD_HEIGHT_PULSES[] = {
    {0, 40, 127}, {120, 40, 127}, {240, 40, 127},
};

#define PATTERN(p, period) { (p), sizeof(p) / sizeof((p)[0]), (period) }

static const haptic_pattern_t OBSTACLE = PATTERN(OBSTACLE_PULSES, 1000);
static const haptic_pattern_t VERY_CLOSE = PATTERN(VERY_CLOSE_PULSES, 600);
static const haptic_pattern_t STAIRS_DOWN = PATTERN(STAIRS_DOWN_PULSES, 1600);
static const haptic_pattern_t HEAD_HEIGHT = PATTERN(HEAD_HEIGHT_PULSES, 900);

const haptic_pattern_t *haptic_pattern_for(cue_t cue)
{
    switch (cue) {
    case CUE_OBSTACLE: return &OBSTACLE;
    case CUE_VERY_CLOSE: return &VERY_CLOSE;
    case CUE_STAIRS_DOWN: return &STAIRS_DOWN;
    case CUE_HEAD_HEIGHT: return &HEAD_HEIGHT;
    default: return NULL;
    }
}

// The haptic vocabulary, ported from the iOS prototype
// (feelpath_ios: ios/Core/Sources/FeelPathCore/HapticPattern.swift).
//
//   Obstacle ahead   2 medium pulses (120 ms, 250 ms apart), every 1.0 s
//   Very close       6 short pulses (50 ms, 100 ms apart), continuous
//   Stairs down      1 long pulse (700 ms), every 1.6 s
//   Head height      3 hard knocks (40 ms, 120 ms apart), every 0.9 s
#pragma once

#include <stdint.h>

#include "detection.h"

typedef struct {
    uint16_t start_ms;
    uint16_t duration_ms;
    uint8_t level;  // 0-127
} haptic_pulse_t;

typedef struct {
    const haptic_pulse_t *pulses;
    uint8_t count;
    uint16_t period_ms;  // time between the starts of two repetitions
} haptic_pattern_t;

// NULL for CUE_CLEAR.
const haptic_pattern_t *haptic_pattern_for(cue_t cue);

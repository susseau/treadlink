#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "speed_point.h"

// Speed jump at a step change: an approach of at most 60 s at the target speed,
// or at a boost speed 1.5 times further from the current one, then 15 s of
// settling at the target speed. The approach ends early once the average heart
// rate reaches the middle of the new range. An estimated target rises by at most
// 1 km/h and has no boost. All speeds in km/h.
// No ESP-IDF dependency; the caller passes time in ms.

typedef enum {
    SPEED_JUMP_OFF,
    SPEED_JUMP_BOOST,
    SPEED_JUMP_TARGET,
} speed_jump_phase_t;

typedef struct {
    speed_point_t current;    // average hr and telemetry speed
    speed_point_t reference;  // the target speed is computed from this point
    bool is_estimated;        // no point measured in the new range, the reference is only the current one
    float center_bpm;         // middle of the new range
    float speed_min_kmh;
    float speed_max_kmh;
    bool allows_boost;
} speed_jump_start_t;

typedef struct {
    uint32_t now_ms;
    bool has_average;
    float average_bpm;
} speed_jump_cycle_t;

typedef enum {
    SPEED_JUMP_STAGE_OFF,
    SPEED_JUMP_STAGE_BOOST_APPROACH,
    SPEED_JUMP_STAGE_TARGET_APPROACH,
    SPEED_JUMP_STAGE_SETTLING,
} speed_jump_stage_t;

// Fields are private to speed_jump.c; the type is public only for static allocation.
typedef struct {
    speed_jump_stage_t stage;
    uint32_t stage_since_ms;
    float center_bpm;
    bool started_below_center;
    float boost_kmh;
    float target_kmh;
} speed_jump_t;

void speed_jump_start(speed_jump_t *jump, const speed_jump_start_t *start,
                      uint32_t now_ms);
// true when the speed to command has changed
bool speed_jump_advance(speed_jump_t *jump, const speed_jump_cycle_t *cycle);
void speed_jump_cancel(speed_jump_t *jump);
// BOOST only while the boost speed is commanded; an approach without boost
// and the settling are SPEED_JUMP_TARGET
speed_jump_phase_t speed_jump_phase(const speed_jump_t *jump);
// Speed of the current phase
float speed_jump_speed_kmh(const speed_jump_t *jump);
float speed_jump_target_kmh(const speed_jump_t *jump);
// km/h from the point moved to another heart rate, not rounded
float speed_jump_speed_at(speed_point_t reference, float hr_bpm);

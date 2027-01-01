#pragma once

#include <stdbool.h>
#include <stdint.h>

// Flat list of heart rate steps in the order they are run.
// No ESP-IDF dependency.

#define WORKOUT_MAX_STEPS 64
#define WORKOUT_NAME_SIZE 64

typedef enum { WORKOUT_JUMP_BOOST, WORKOUT_JUMP_DIRECT } workout_jump_mode_t;

// What a step is for; only shown, never used by the regulation
typedef enum {
    WORKOUT_STEP_NONE,  // not given or unknown
    WORKOUT_STEP_WARMUP,
    WORKOUT_STEP_INTERVAL,
    WORKOUT_STEP_RECOVERY,
    WORKOUT_STEP_REST,
    WORKOUT_STEP_COOLDOWN,
} workout_step_kind_t;

// int, so a value out of range reaches validation unchanged
typedef struct {
    int hr_low;
    int hr_high;
    int duration_s;
    uint8_t repeat;        // 1-based; 0 outside a group
    uint8_t repeat_count;  // 0 outside a group
    uint8_t kind;          // workout_step_kind_t
} workout_step_t;

typedef struct {
    workout_step_t steps[WORKOUT_MAX_STEPS];
    uint8_t step_count;
    workout_jump_mode_t jump;
    char name[WORKOUT_NAME_SIZE];  // UTF-8 ending with a NUL; empty without a name
} workout_plan_t;

bool workout_plan_is_valid(const workout_plan_t *plan, int hr_max_bpm);
uint32_t workout_plan_duration_s(const workout_plan_t *plan);
// Seconds from the workout start to the end of the step
uint32_t workout_plan_step_end_s(const workout_plan_t *plan, uint8_t step_index);
// NULL for WORKOUT_STEP_NONE and for a value outside the enum
const char *workout_step_kind_name(workout_step_kind_t kind);
// WORKOUT_STEP_NONE for an unknown name
workout_step_kind_t workout_step_kind_from_name(const char *name);

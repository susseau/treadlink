#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "hr_regulator.h"
#include "hr_speed_memory.h"
#include "speed_jump.h"
#include "step_points.h"
#include "workout_plan.h"
#include "workout_trace.h"

// Heart rate workout made of steps: waits for the belt to start, then lets the
// regulator pick the speed that keeps the heart rate inside the range of the
// current step until the time of all steps is up. A step with another range
// starts with a speed jump. All speeds in km/h.
// No ESP-IDF dependency; the caller passes time in ms.

typedef enum {
    WORKOUT_IDLE, WORKOUT_ARMED, WORKOUT_RUNNING, WORKOUT_HR_LOST,
    WORKOUT_HR_HIGH, WORKOUT_STOPPED, WORKOUT_FINISHED,
} workout_state_t;

typedef struct { float speed_max_kmh; float speed_min_kmh; uint8_t hr_max_bpm; } workout_limits_t;

typedef enum {
    WORKOUT_START_OK, WORKOUT_START_INVALID, WORKOUT_START_NO_CONTROL, WORKOUT_START_ACTIVE,
} workout_start_result_t;

typedef struct {
    float speed_kmh;      // telemetry, already in km/h
    uint32_t distance_m;  // since the treadmill connected; never falls during a workout
    uint8_t hr_bpm;       // 0 = none
    uint16_t elapsed_s;
    bool has_elapsed;
    bool belt_stopped;    // the belt stands, although speed_kmh repeats its last speed
} workout_telemetry_t;

typedef enum { WORKOUT_LIFECYCLE_STARTED, WORKOUT_LIFECYCLE_ENDED } workout_lifecycle_t;

// protect_speed slows the belt for safety: the adapter repeats it until the belt confirms
// it, and no regulate_speed cancels it before that. trace and lifecycle may be NULL
typedef struct {
    void (*regulate_speed)(float speed_kmh, void *ctx);
    void (*protect_speed)(float speed_kmh, void *ctx);
    void (*stop)(void *ctx);
    void (*log)(char level, const char *text, void *ctx);
    void (*trace)(const workout_trace_sample_t *sample, void *ctx);  // every 5 s of the workout
    void (*lifecycle)(workout_lifecycle_t event, void *ctx);         // once at start, once at end
    void *ctx;
} workout_io_t;

typedef struct {
    workout_state_t state;
    char name[WORKOUT_NAME_SIZE]; // of the plan; empty without a name and in idle
    uint8_t step;         // 1-based; 0 in idle
    uint8_t step_count;   // 0 in idle
    uint8_t hr_low;       // of the current step
    uint8_t hr_high;
    uint8_t repeat;       // 1-based; 0 outside a group
    uint8_t repeat_count; // 0 outside a group
    uint32_t remaining_s; // of the whole workout
    uint32_t duration_s;  // of the whole plan; 0 in idle
    uint32_t distance_m;  // since the workout started; 0 in idle and armed
    uint32_t step_remaining_s;
    bool has_next;
    workout_step_t next_step; // valid only with has_next
    float target_kmh;
    bool has_target;      // true after the first set_speed or adopted manual change
} workout_status_t;

// The plan with what was known about its steps and the limits at the start of the workout
typedef struct {
    workout_plan_t plan;
    workout_limits_t limits;
    float usual_speeds_kmh[WORKOUT_MAX_STEPS]; // 0 = no usual speed
} workout_started_plan_t;

// A command replaced before the belt confirmed it may still be executed
typedef struct {
    bool active;
    float awaited_kmh;   // the superseded command, then the newest one
    float newest_kmh;
    uint32_t since_ms;
} command_lag_t;

// Fields are private to the component; the type is public only for static allocation.
typedef struct {
    workout_io_t io;
    hr_reg_params_t params;
    hr_reg_t regulator;
    workout_state_t state;
    workout_plan_t plan;
    float usual_speeds_kmh[WORKOUT_MAX_STEPS]; // of plan.steps, 0 = none; set only at start
    uint8_t step_index;           // current step in plan.steps
    workout_limits_t limits;      // copied at start: locked until the workout ends
    uint32_t running_since_ms;
    // Counted here, because a page opened or refreshed mid-workout cannot know where it started
    uint32_t start_distance_m;
    uint32_t distance_m;          // since start_distance_m; keeps the last value after the end
    uint16_t first_elapsed_s;     // first telemetry after start: the belt runs once it is exceeded
    bool has_previous_elapsed;
    uint16_t previous_elapsed_s;
    uint32_t last_elapsed_rise_ms;
    uint32_t last_hr_packet_ms;
    float telemetry_kmh;
    uint32_t telemetry_ms;        // when telemetry_kmh came
    bool belt_stopped;            // from telemetry
    uint8_t last_hr_bpm;          // from telemetry, 0 = none
    uint32_t next_trace_ms;
    float floor_kmh;              // speed_min_kmh, or console speed below it
    float target_kmh;
    bool has_target;
    bool target_confirmed;
    command_lag_t command_lag;
    speed_jump_t jump;            // off outside running
    uint32_t jump_command_ms;     // last command of the jump: its confirmation deadline counts from here
    step_points_t step_points;    // of this workout only: cleared at start
    hr_speed_memory_t memory;     // between workouts: survives start, grows only when a workout ends
    bool has_unsaved_memory;      // a workout added a point the caller has not taken yet
    bool belt_standing;
    uint32_t belt_standing_since_ms;
    bool over_max_latched;        // console speed above the maximum already answered with a command
    bool stop_timer_running;      // heart rate protection counts down to Stop
    uint32_t stop_timer_since_ms;
    uint32_t stopped_remaining_s; // remaining time frozen at Stop
} workout_t;

void workout_init(workout_t *w, const workout_io_t *io, const hr_reg_params_t *params);
// Speeds remembered by earlier workouts, e.g. read from flash after a restart
void workout_load_memory(workout_t *w, const hr_speed_memory_t *memory);
// true once after a workout that added a point: the caller saves the memory
bool workout_take_unsaved_memory(workout_t *w, hr_speed_memory_t *memory);
workout_start_result_t workout_start(workout_t *w, const workout_plan_t *plan,
                                     const workout_limits_t *limits, bool has_control,
                                     uint32_t now_ms);
// Ends the workout; a workout in progress also slows the belt to the minimum speed as a
// safety command
void workout_stop(workout_t *w);
void workout_on_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
void workout_on_disconnect(workout_t *w);
void workout_tick(workout_t *w, uint32_t now_ms);   // called every ~1 s
workout_status_t workout_get_status(const workout_t *w, uint32_t now_ms);
// The plan of the last workout as it was started, also after its end
void workout_copy_started_plan(const workout_t *w,
                               workout_started_plan_t *started);
const char *workout_state_name(workout_state_t state);  // "idle", "armed", "running", "hr_lost", "hr_high", "stopped", "finished"

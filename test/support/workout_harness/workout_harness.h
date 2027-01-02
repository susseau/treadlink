#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "workout.h"

#define HARNESS_FLOAT_TOLERANCE 0.001f
#define HARNESS_MAX_RECORDED 64
#define HARNESS_LOG_TEXT_SIZE 96
#define HARNESS_FEED_PERIOD_MS 1000
#define HARNESS_MAX_TRACE_ROWS 160

typedef struct {
    float speed_kmh;
    bool safety;
} harness_speed_command_t;

// Shared state read directly by the tests instead of growing the interface with accessors
typedef struct {
    workout_t workout;
    uint32_t now_ms;
    uint16_t elapsed_s;
    uint32_t distance_m;
    bool belt_stopped;  // sent with every packet
    harness_speed_command_t speed_commands[HARNESS_MAX_RECORDED];
    int speed_command_count;
    int stop_count;
    char log_levels[HARNESS_MAX_RECORDED];
    char log_texts[HARNESS_MAX_RECORDED][HARNESS_LOG_TEXT_SIZE];
    int log_count;
    workout_trace_sample_t trace_rows[HARNESS_MAX_TRACE_ROWS];
    int trace_row_count;
    workout_lifecycle_t lifecycle_events[HARNESS_MAX_RECORDED];
    int lifecycle_event_count;
} harness_state_t;

extern harness_state_t harness;
extern const workout_io_t harness_io;
extern const workout_limits_t HARNESS_LIMITS;
extern const workout_plan_t HARNESS_TEN_MINUTE_PLAN;
extern const workout_plan_t HARNESS_ONE_MINUTE_PLAN;

workout_plan_t harness_one_step_plan(int hr_low, int hr_high, int duration_s);
void harness_reset(void);
void harness_load_memory_point(speed_point_t point);  // the only point in the memory
workout_start_result_t harness_start_workout(const workout_plan_t *plan);
workout_status_t harness_status(void);
void harness_feed_moving(float speed_kmh, uint8_t hr_bpm);
void harness_feed_standing(float speed_kmh, uint8_t hr_bpm);
void harness_start_running(const workout_plan_t *plan, float speed_kmh);
void harness_feed_one_minute_plan_to_its_end(void);
void harness_run_until_finished(void);
void harness_run_until_stopped_by_high_hr(void);
void harness_run_with_confirmed_target(float target_kmh);
void harness_assert_speed_command(int index, float speed_kmh, bool safety);
void harness_assert_last_log(char level, const char *text);

#pragma once

#include <stdint.h>
#include "run_metrics.h"
#include "runner_sim.h"
#include "workout.h"

// Whole workout on the simulated runner: the runner's readings go to the workout
// as treadmill telemetry and the workout's speed commands go back to the runner.
// Simulated time starts at 0 s and grows by one second per call.

typedef struct {
    runner_sim_params_t params;
    float speed_kmh;  // at the start
    float hr_bpm;
} workout_sim_runner_t;

// State read directly by the tests instead of growing the interface with accessors.
// The workout keeps a pointer to this struct: do not copy or move it after workout_sim_init.
typedef struct {
    runner_sim_t runner;
    workout_t workout;
    uint32_t now_s;
    run_metrics_t *metrics;
} workout_sim_t;

void workout_sim_init(workout_sim_t *sim, const workout_sim_runner_t *runner);
workout_start_result_t workout_sim_start(workout_sim_t *sim, const workout_plan_t *plan,
                                         const workout_limits_t *limits);
// Required before the first second; a later call switches the measures from the next second
void workout_sim_measure(workout_sim_t *sim, run_metrics_t *metrics);
// Returns the workout status after this second
workout_status_t workout_sim_run_second(workout_sim_t *sim);

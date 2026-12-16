#pragma once

#include <stdbool.h>
#include <stdint.h>

// Measures of one closed-loop run for regulator tests: how fast the heart rate
// enters the target range, how well it stays there and how calm the speed
// commands are. The caller notes every simulated second and every command.

typedef struct {
    uint8_t hr_low, hr_high;
    uint32_t mean_from_s;             // mean heart rate counts after this second
    bool entered_range;
    uint32_t first_entry_s;
    uint32_t longest_outside_after_entry_s;
    bool settled;                     // 30 s in a row inside the range
    uint32_t settled_since_s;
    float hr_sum_bpm; uint32_t hr_count;
    float highest_speed_kmh;
    uint32_t command_count;
    uint32_t direction_changes_after_entry;
    uint32_t shortest_command_gap_s;  // UINT32_MAX before a second command
    float largest_step_in_range_kmh;
    float largest_step_outside_kmh;
    // Private to run_metrics.c
    bool has_streak;
    bool is_streak_inside;
    uint32_t streak_start_s;
    uint32_t last_command_s;
    bool was_last_command_up;
} run_metrics_t;

typedef struct { uint8_t hr_low, hr_high; uint32_t mean_from_s; } run_metrics_range_t;
typedef struct { uint32_t now_s; uint8_t hr_bpm; float speed_kmh; } run_metrics_second_t;
typedef struct {
    uint32_t now_s;
    float from_kmh, to_kmh;
    bool avg_in_range;              // regulator's average HR inside the range, as for its step limit
} run_metrics_command_t;

void run_metrics_init(run_metrics_t *m, run_metrics_range_t range);
void run_metrics_note_second(run_metrics_t *m, run_metrics_second_t second);
void run_metrics_note_command(run_metrics_t *m, run_metrics_command_t command);
float run_metrics_mean_hr_bpm(const run_metrics_t *m);

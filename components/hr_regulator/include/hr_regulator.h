#pragma once

#include <stdbool.h>
#include <stdint.h>

// Heart rate -> treadmill speed regulator: incremental PI towards the middle of
// the range, with a +-2 bpm zone around it counted as no error. Commands go at
// most every 15 s and change speed by at most 0.1 km/h with the average heart
// rate in range, 0.5 km/h outside it. The ramp (average heart rate below the
// range, speed below 5 km/h) has two exceptions: it speeds up every 10 s, and
// from below 2.5 km/h it goes to 2.5 km/h in one step. All speeds in km/h.
// No ESP-IDF dependency; the caller passes time in ms.

#define HR_REG_SAMPLE_CAPACITY 64
// One 0.1 km/h step, less a margin for float rounding in the comparison
#define HR_REG_MIN_CHANGE_KMH (0.1f - 0.001f)

typedef struct {
    uint32_t cycle_ms;              // 5000: computation cycle
    uint32_t hr_window_ms;          // moving average window, 5000-10000
    float center_zone_bpm;          // 2: error within +-zone counts as 0
    float kp_kmh_per_bpm;           // proportional gain on the error change
    float ki_kmh_per_bpm_s;         // integral gain on error x time
    uint32_t command_gap_ms;        // 15000: min time between commands, except speeding up in the ramp
    float step_in_range_kmh;        // 0.1: max |command| with average HR in range
    float step_out_of_range_kmh;    // 0.5: max |command| outside the range, except the first ramp step
    float ramp_first_kmh;           // 2.5: speed the ramp enters in one step
    float ramp_end_kmh;             // 5.0: no ramp from this speed up
    uint32_t ramp_gap_ms;           // 10000: min time before speeding up in the ramp
} hr_reg_params_t;

typedef struct { float dv_p_kmh; float dv_i_kmh; } hr_reg_cycle_t;

typedef struct { float min_kmh; float max_kmh; } hr_reg_speed_limits_t;

extern const hr_reg_params_t HR_REG_DEFAULT_PARAMS;

typedef struct {
    uint32_t now_ms;
    float current_kmh;   // speed the regulator starts from
    float floor_kmh;     // speed_min_kmh, or console speed below it
    float max_kmh;       // speed_max_kmh
} hr_reg_input_t;

typedef struct {
    uint8_t hr_bpm;
    uint32_t at_ms;
} hr_reg_sample_t;

// Fields are private to hr_regulator.c; the type is public only for static allocation.
typedef struct {
    hr_reg_params_t params;
    uint8_t hr_low;
    uint8_t hr_high;
    hr_reg_sample_t samples[HR_REG_SAMPLE_CAPACITY];
    uint8_t sample_count;
    uint8_t next_sample_index;
    float setpoint_kmh;
    bool has_setpoint;
    float previous_error_bpm;
    bool has_previous_error;
    uint32_t last_cycle_ms;
    bool has_cycle;
    uint32_t last_command_ms;
    bool has_command;
    hr_reg_cycle_t last_cycle;
} hr_reg_t;

void hr_reg_init(hr_reg_t *reg, const hr_reg_params_t *params, uint8_t hr_low, uint8_t hr_high);
void hr_reg_set_range(hr_reg_t *reg, uint8_t hr_low, uint8_t hr_high);
void hr_reg_add_sample(hr_reg_t *reg, uint8_t hr_bpm, uint32_t now_ms);  // fresh readings only
// true + *target_kmh when speed should change; false = keep current speed
bool hr_reg_step(hr_reg_t *reg, const hr_reg_input_t *in, float *target_kmh);
// The next cycle takes the setpoint from in->current_kmh again
void hr_reg_resync(hr_reg_t *reg);
// false when no fresh sample lies in the window
bool hr_reg_average_bpm(const hr_reg_t *reg, uint32_t now_ms, float *average_bpm);
// P and I increments of the last computed cycle; zeros before the first one
hr_reg_cycle_t hr_reg_last_cycle(const hr_reg_t *reg);
// Rounds to 0.1 km/h, then clamps, so a limit off the 0.1 grid is never exceeded
float hr_reg_round_speed(float speed_kmh, hr_reg_speed_limits_t limits);

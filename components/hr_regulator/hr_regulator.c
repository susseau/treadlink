#include "hr_regulator.h"
#include <math.h>
#include <string.h>

#define MS_PER_S 1000.0f
#define STEPS_PER_KMH 10.0f  // speeds are commanded in 0.1 km/h steps

// Kp, Ki and the window come from a scan on the runner simulator
// (test/test_regulator_sim): Kp 0.005-0.03, Ki 0.0016-0.005, window 5-10 s, runner gain
// 5-10 bpm per km/h, time constant 40-90 s, 10 noise seeds.
// Ki of 0.0016 climbs into a higher range no faster than the step regulator,
// Kp from 0.03 up turns the speed back and forth on heart rate noise. The values sit
// in the middle of the passing region.
// The ramp gap of 10 s is longer than the 6 s the command queue first waits for a
// confirmation, but shorter than its two attempts together (about 13 s); the queue keeps
// counting attempts when the same speed comes again. The regulator itself does not wait
// for a confirmation: a belt that takes over 10 s to change speed gets the next command
// earlier, as it does after 15 s outside the ramp.
const hr_reg_params_t HR_REG_DEFAULT_PARAMS = {
    .cycle_ms = 5000,
    .hr_window_ms = 8000,
    .center_zone_bpm = 2.0f,
    .kp_kmh_per_bpm = 0.015f,
    .ki_kmh_per_bpm_s = 0.003f,
    .command_gap_ms = 15000,
    .step_in_range_kmh = 0.1f,
    .step_out_of_range_kmh = 0.5f,
    .ramp_first_kmh = 2.5f,
    .ramp_end_kmh = 5.0f,
    .ramp_gap_ms = 10000,
};

static bool start_cycle(hr_reg_t *reg, uint32_t now_ms);
static void advance_setpoint(hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm);
static float error_from_center(const hr_reg_t *reg, float average_bpm);
static bool try_compute_due_command(const hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm,
                                    float *command_kmh);
static bool is_ramp(const hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm);
static bool is_below_ramp_first(const hr_reg_t *reg, float current_kmh);
static bool try_compute_ramp_first_command(const hr_reg_t *reg, const hr_reg_input_t *in, float *command_kmh);
static bool try_compute_limited_command(const hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm,
                                        float *command_kmh);
static bool is_command_gap_over(const hr_reg_t *reg, uint32_t now_ms, uint32_t gap_ms);
static void accept_command(hr_reg_t *reg, uint32_t now_ms, float command_kmh);
static float round_to_step(float speed_kmh);
static float clampf(float value, float low, float high);

void hr_reg_init(hr_reg_t *reg, const hr_reg_params_t *params, uint8_t hr_low, uint8_t hr_high)
{
    memset(reg, 0, sizeof(*reg));
    reg->params = *params;
    hr_reg_set_range(reg, hr_low, hr_high);
}

void hr_reg_set_range(hr_reg_t *reg, uint8_t hr_low, uint8_t hr_high)
{
    reg->hr_low = hr_low;
    reg->hr_high = hr_high;
}

void hr_reg_add_sample(hr_reg_t *reg, uint8_t hr_bpm, uint32_t now_ms)
{
    reg->samples[reg->next_sample_index] = (hr_reg_sample_t){ .hr_bpm = hr_bpm, .at_ms = now_ms };
    reg->next_sample_index = (uint8_t)((reg->next_sample_index + 1) % HR_REG_SAMPLE_CAPACITY);
    if (reg->sample_count < HR_REG_SAMPLE_CAPACITY) {
        reg->sample_count++;
    }
}

bool hr_reg_step(hr_reg_t *reg, const hr_reg_input_t *in, float *target_kmh)
{
    if (!start_cycle(reg, in->now_ms)) {
        return false;
    }
    float average_bpm;
    if (!hr_reg_average_bpm(reg, in->now_ms, &average_bpm)) {
        reg->last_cycle = (hr_reg_cycle_t){ 0 };
        return false;
    }
    advance_setpoint(reg, in, average_bpm);
    float command_kmh;
    if (!try_compute_due_command(reg, in, average_bpm, &command_kmh)) {
        return false;
    }
    accept_command(reg, in->now_ms, command_kmh);
    *target_kmh = command_kmh;
    return true;
}

// The excess beyond the step limit is dropped, so a cut step does not wind up the integral
static void accept_command(hr_reg_t *reg, uint32_t now_ms, float command_kmh)
{
    reg->setpoint_kmh = command_kmh;
    reg->last_command_ms = now_ms;
    reg->has_command = true;
}

void hr_reg_resync(hr_reg_t *reg)
{
    reg->has_setpoint = false;
}

bool hr_reg_average_bpm(const hr_reg_t *reg, uint32_t now_ms, float *average_bpm)
{
    uint32_t sum_bpm = 0;
    uint32_t count = 0;
    for (uint8_t i = 0; i < reg->sample_count; i++) {
        if (now_ms - reg->samples[i].at_ms <= reg->params.hr_window_ms) {
            sum_bpm += reg->samples[i].hr_bpm;
            count++;
        }
    }
    if (count == 0) {
        return false;
    }
    *average_bpm = (float)sum_bpm / (float)count;
    return true;
}

hr_reg_cycle_t hr_reg_last_cycle(const hr_reg_t *reg)
{
    return reg->last_cycle;
}

float hr_reg_round_speed(float speed_kmh, hr_reg_speed_limits_t limits)
{
    return clampf(round_to_step(speed_kmh), limits.min_kmh, limits.max_kmh);
}

static bool start_cycle(hr_reg_t *reg, uint32_t now_ms)
{
    if (reg->has_cycle && now_ms - reg->last_cycle_ms < reg->params.cycle_ms) {
        return false;
    }
    reg->last_cycle_ms = now_ms;
    reg->has_cycle = true;
    return true;
}

// Incremental PI: every cycle adds Kp x error change + Ki x error x cycle time,
// also when no command goes out
static void advance_setpoint(hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm)
{
    const hr_reg_params_t *params = &reg->params;
    if (!reg->has_setpoint) {
        reg->setpoint_kmh = in->current_kmh;
        reg->has_setpoint = true;
        reg->has_previous_error = false;
    }
    float error_bpm = error_from_center(reg, average_bpm);
    float dv_p_kmh = reg->has_previous_error ? params->kp_kmh_per_bpm * (error_bpm - reg->previous_error_bpm) : 0.0f;
    float dv_i_kmh = params->ki_kmh_per_bpm_s * error_bpm * (float)params->cycle_ms / MS_PER_S;
    reg->previous_error_bpm = error_bpm;
    reg->has_previous_error = true;
    reg->last_cycle = (hr_reg_cycle_t){ .dv_p_kmh = dv_p_kmh, .dv_i_kmh = dv_i_kmh };
    reg->setpoint_kmh = clampf(reg->setpoint_kmh + dv_p_kmh + dv_i_kmh, in->floor_kmh, in->max_kmh);
}

// Positive below the center (speed up), negative above it (slow down), 0 inside the zone
static float error_from_center(const hr_reg_t *reg, float average_bpm)
{
    float center_bpm = ((float)reg->hr_low + (float)reg->hr_high) / 2.0f;
    float error_bpm = center_bpm - average_bpm;
    return fabsf(error_bpm) <= reg->params.center_zone_bpm ? 0.0f : error_bpm;
}

// false when the speed should stay or the gap after the previous command is not over
static bool try_compute_due_command(const hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm,
                                    float *command_kmh)
{
    bool in_ramp = is_ramp(reg, in, average_bpm);
    bool has_change = in_ramp && is_below_ramp_first(reg, in->current_kmh)
        ? try_compute_ramp_first_command(reg, in, command_kmh)
        : try_compute_limited_command(reg, in, average_bpm, command_kmh);
    if (!has_change) {
        return false;
    }
    bool speeds_up_in_ramp = in_ramp && *command_kmh > in->current_kmh;
    uint32_t gap_ms = speeds_up_in_ramp ? reg->params.ramp_gap_ms : reg->params.command_gap_ms;
    return is_command_gap_over(reg, in->now_ms, gap_ms);
}

static bool is_ramp(const hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm)
{
    return average_bpm < (float)reg->hr_low && in->current_kmh < reg->params.ramp_end_kmh;
}

static bool is_below_ramp_first(const hr_reg_t *reg, float current_kmh)
{
    return reg->params.ramp_first_kmh - current_kmh >= HR_REG_MIN_CHANGE_KMH;
}

// false when the speed limits leave less than one 0.1 km/h step of change
static bool try_compute_ramp_first_command(const hr_reg_t *reg, const hr_reg_input_t *in, float *command_kmh)
{
    hr_reg_speed_limits_t limits = { .min_kmh = in->floor_kmh, .max_kmh = in->max_kmh };
    *command_kmh = hr_reg_round_speed(reg->params.ramp_first_kmh, limits);
    return fabsf(*command_kmh - in->current_kmh) >= HR_REG_MIN_CHANGE_KMH;
}

// false when the rounded setpoint is less than one 0.1 km/h step from the current speed
static bool try_compute_limited_command(const hr_reg_t *reg, const hr_reg_input_t *in, float average_bpm,
                                        float *command_kmh)
{
    float change_kmh = round_to_step(reg->setpoint_kmh) - in->current_kmh;
    if (fabsf(change_kmh) < HR_REG_MIN_CHANGE_KMH) {
        return false;
    }
    bool in_range = average_bpm >= (float)reg->hr_low && average_bpm <= (float)reg->hr_high;
    float limit_kmh = in_range ? reg->params.step_in_range_kmh : reg->params.step_out_of_range_kmh;
    float stepped_kmh = in->current_kmh + clampf(change_kmh, -limit_kmh, limit_kmh);
    hr_reg_speed_limits_t limits = { .min_kmh = in->floor_kmh, .max_kmh = in->max_kmh };
    *command_kmh = hr_reg_round_speed(stepped_kmh, limits);
    return true;
}

static bool is_command_gap_over(const hr_reg_t *reg, uint32_t now_ms, uint32_t gap_ms)
{
    return !reg->has_command || now_ms - reg->last_command_ms >= gap_ms;
}

static float round_to_step(float speed_kmh)
{
    return roundf(speed_kmh * STEPS_PER_KMH) / STEPS_PER_KMH;
}

static float clampf(float value, float low, float high)
{
    return fminf(fmaxf(value, low), high);
}

#include "hr_regulator.h"
#include <math.h>
#include <string.h>

#define MS_PER_MIN 60000.0f
#define MIN_TREND_SPAN_MS 5000
#define MIN_CHANGE_KMH 0.05f

const hr_reg_params_t HR_REG_DEFAULT_PARAMS = {
    .cycle_ms = 5000,
    .hr_window_ms = 10000,
    .trend_window_ms = 30000,
    .horizon_ms = 30000,
    .gain_kmh_per_bpm = 0.05f,
    .max_step_kmh = 0.5f,
    // 0.2 km/h per cycle: a rise that is not a multiple of 0.1 km/h is partly lost in rounding
    .max_rise_kmh_per_min = 2.4f,
};

static bool predict_hr(const hr_reg_t *reg, uint32_t now_ms, float *predicted_bpm);
static bool average_hr(const hr_reg_t *reg, uint32_t now_ms, float *average_bpm);
static float trend_bpm_per_min(const hr_reg_t *reg, uint32_t now_ms);
static float error_outside_range(const hr_reg_t *reg, float predicted_bpm);
static float limited_step(const hr_reg_t *reg, float error_bpm, uint32_t now_ms);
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
    if (reg->has_changed_speed && in->now_ms - reg->last_change_ms < reg->params.cycle_ms) {
        return false;
    }
    float predicted_bpm;
    if (!predict_hr(reg, in->now_ms, &predicted_bpm)) {
        return false;
    }
    float error_bpm = error_outside_range(reg, predicted_bpm);
    if (error_bpm == 0.0f) {
        return false;
    }

    float step_kmh = limited_step(reg, error_bpm, in->now_ms);
    float rounded_kmh = roundf((in->current_kmh + step_kmh) * 10.0f) / 10.0f;
    // Clamp last: rounding a clamped value could cross a limit that is not a multiple of 0.1 km/h
    float limited_kmh = clampf(rounded_kmh, in->floor_kmh, in->max_kmh);
    if (fabsf(limited_kmh - in->current_kmh) < MIN_CHANGE_KMH) {
        return false;
    }

    reg->has_changed_speed = true;
    reg->last_change_ms = in->now_ms;
    *target_kmh = limited_kmh;
    return true;
}

static bool predict_hr(const hr_reg_t *reg, uint32_t now_ms, float *predicted_bpm)
{
    float average_bpm;
    if (!average_hr(reg, now_ms, &average_bpm)) {
        return false;
    }
    *predicted_bpm = average_bpm + trend_bpm_per_min(reg, now_ms) * (float)reg->params.horizon_ms / MS_PER_MIN;
    return true;
}

static bool is_within(const hr_reg_sample_t *sample, uint32_t now_ms, uint32_t window_ms)
{
    return now_ms - sample->at_ms <= window_ms;
}

static bool average_hr(const hr_reg_t *reg, uint32_t now_ms, float *average_bpm)
{
    uint32_t sum_bpm = 0;
    uint32_t count = 0;
    for (uint8_t i = 0; i < reg->sample_count; i++) {
        if (is_within(&reg->samples[i], now_ms, reg->params.hr_window_ms)) {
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

// Least-squares slope over the trend window. Time is measured back from now,
// so the sums stay small and the result does not depend on uptime.
static float trend_bpm_per_min(const hr_reg_t *reg, uint32_t now_ms)
{
    float count = 0.0f, sum_age = 0.0f, sum_hr = 0.0f, sum_age_hr = 0.0f, sum_age_squared = 0.0f;
    uint32_t oldest_age_ms = 0, newest_age_ms = UINT32_MAX;
    for (uint8_t i = 0; i < reg->sample_count; i++) {
        const hr_reg_sample_t *sample = &reg->samples[i];
        if (!is_within(sample, now_ms, reg->params.trend_window_ms)) {
            continue;
        }
        uint32_t age_ms = now_ms - sample->at_ms;
        oldest_age_ms = age_ms > oldest_age_ms ? age_ms : oldest_age_ms;
        newest_age_ms = age_ms < newest_age_ms ? age_ms : newest_age_ms;
        count += 1.0f;
        sum_age += (float)age_ms;
        sum_hr += (float)sample->hr_bpm;
        sum_age_hr += (float)age_ms * (float)sample->hr_bpm;
        sum_age_squared += (float)age_ms * (float)age_ms;
    }
    if (count < 2.0f || oldest_age_ms - newest_age_ms < MIN_TREND_SPAN_MS) {
        return 0.0f;
    }
    float bpm_per_ms_of_age = (count * sum_age_hr - sum_age * sum_hr) / (count * sum_age_squared - sum_age * sum_age);
    return -bpm_per_ms_of_age * MS_PER_MIN;
}

// Positive below the range (speed up), negative above it (slow down), 0 inside
static float error_outside_range(const hr_reg_t *reg, float predicted_bpm)
{
    if (predicted_bpm < (float)reg->hr_low) {
        return (float)reg->hr_low - predicted_bpm;
    }
    if (predicted_bpm > (float)reg->hr_high) {
        return (float)reg->hr_high - predicted_bpm;
    }
    return 0.0f;
}

static float limited_step(const hr_reg_t *reg, float error_bpm, uint32_t now_ms)
{
    const hr_reg_params_t *params = &reg->params;
    float step_kmh = clampf(params->gain_kmh_per_bpm * error_bpm, -params->max_step_kmh, params->max_step_kmh);
    if (step_kmh <= 0.0f) {
        return step_kmh;
    }
    uint32_t since_change_ms = reg->has_changed_speed ? now_ms - reg->last_change_ms : params->cycle_ms;
    return fminf(step_kmh, params->max_rise_kmh_per_min * (float)since_change_ms / MS_PER_MIN);
}

static float clampf(float value, float low, float high)
{
    return fminf(fmaxf(value, low), high);
}

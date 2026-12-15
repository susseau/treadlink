#pragma once

#include <stdbool.h>
#include <stdint.h>

// Heart rate -> treadmill speed regulator: keeps the heart rate inside a range
// with a step proportional to the distance from the range and a trend term that
// reacts before the heart rate leaves the range. All speeds in km/h.
// No ESP-IDF dependency; the caller passes time in ms.

#define HR_REG_SAMPLE_CAPACITY 64

typedef struct {
    uint32_t cycle_ms;            // min. time between speed changes
    uint32_t hr_window_ms;        // moving average window
    uint32_t trend_window_ms;     // least-squares trend window
    uint32_t horizon_ms;          // prediction horizon
    float gain_kmh_per_bpm;       // step per bpm outside the range
    float max_step_kmh;           // max |change| per cycle
    float max_rise_kmh_per_min;   // rise rate limit (falls are not limited)
} hr_reg_params_t;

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
    bool has_changed_speed;
    uint32_t last_change_ms;
} hr_reg_t;

void hr_reg_init(hr_reg_t *reg, const hr_reg_params_t *params, uint8_t hr_low, uint8_t hr_high);
void hr_reg_set_range(hr_reg_t *reg, uint8_t hr_low, uint8_t hr_high);
void hr_reg_add_sample(hr_reg_t *reg, uint8_t hr_bpm, uint32_t now_ms);  // fresh readings only
// true + *target_kmh when speed should change; false = keep current speed
bool hr_reg_step(hr_reg_t *reg, const hr_reg_input_t *in, float *target_kmh);

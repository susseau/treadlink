#pragma once

#include <stdbool.h>
#include <stdint.h>

// Step regulator like qdomyos-zwift, the baseline the new regulator is compared
// with: every 10 s it moves the speed by 0.2 km/h when the 20 s heart rate
// average is outside the range.

#define STEP_REG_SAMPLE_CAPACITY 32

typedef struct {
    uint8_t hr_bpm;
    uint32_t at_ms;
} step_reg_sample_t;

// Fields are private to step_regulator.c; the type is public only for static allocation.
typedef struct {
    uint8_t hr_low;
    uint8_t hr_high;
    step_reg_sample_t samples[STEP_REG_SAMPLE_CAPACITY];
    uint8_t sample_count;
    uint8_t next_sample_index;
    uint32_t last_decision_ms;
} step_reg_t;

void step_reg_init(step_reg_t *reg, uint8_t hr_low, uint8_t hr_high);
void step_reg_set_range(step_reg_t *reg, uint8_t hr_low, uint8_t hr_high);
void step_reg_add_sample(step_reg_t *reg, uint8_t hr_bpm, uint32_t now_ms);
bool step_reg_step(step_reg_t *reg, uint32_t now_ms, float current_kmh, float *target_kmh);

#include "step_regulator.h"
#include <string.h>

// The sample ring buffer and average_hr are copied from hr_regulator.c, the source.
// The copy is intended: the baseline must not change when the regulator under test does.

#define DECISION_PERIOD_MS 10000
#define AVERAGE_WINDOW_MS 20000
#define STEP_KMH 0.2f
#define MIN_KMH 1.6f
#define MAX_KMH 11.0f

static bool average_hr(const step_reg_t *reg, uint32_t now_ms, float *average_bpm);

void step_reg_init(step_reg_t *reg, uint8_t hr_low, uint8_t hr_high)
{
    memset(reg, 0, sizeof(*reg));
    step_reg_set_range(reg, hr_low, hr_high);
}

void step_reg_set_range(step_reg_t *reg, uint8_t hr_low, uint8_t hr_high)
{
    reg->hr_low = hr_low;
    reg->hr_high = hr_high;
}

void step_reg_add_sample(step_reg_t *reg, uint8_t hr_bpm, uint32_t now_ms)
{
    reg->samples[reg->next_sample_index] = (step_reg_sample_t){ .hr_bpm = hr_bpm, .at_ms = now_ms };
    reg->next_sample_index = (uint8_t)((reg->next_sample_index + 1) % STEP_REG_SAMPLE_CAPACITY);
    if (reg->sample_count < STEP_REG_SAMPLE_CAPACITY) {
        reg->sample_count++;
    }
}

bool step_reg_step(step_reg_t *reg, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    if (now_ms - reg->last_decision_ms < DECISION_PERIOD_MS) {
        return false;
    }
    float average_bpm;
    if (!average_hr(reg, now_ms, &average_bpm)) {
        return false;
    }
    reg->last_decision_ms = now_ms;

    float step_kmh = 0.0f;
    if (average_bpm < (float)reg->hr_low) {
        step_kmh = STEP_KMH;
    } else if (average_bpm > (float)reg->hr_high) {
        step_kmh = -STEP_KMH;
    } else {
        return false;
    }
    float stepped_kmh = current_kmh + step_kmh;
    *target_kmh = stepped_kmh < MIN_KMH ? MIN_KMH : stepped_kmh > MAX_KMH ? MAX_KMH : stepped_kmh;
    return true;
}

static bool average_hr(const step_reg_t *reg, uint32_t now_ms, float *average_bpm)
{
    uint32_t sum_bpm = 0;
    uint32_t count = 0;
    for (uint8_t i = 0; i < reg->sample_count; i++) {
        if (now_ms - reg->samples[i].at_ms <= AVERAGE_WINDOW_MS) {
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

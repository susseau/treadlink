#include "workout_plan.h"
#include <stddef.h>
#include <string.h>

#define MIN_STEP_DURATION_S 30
#define MIN_DURATION_S 60
#define MAX_DURATION_S 7200
#define STEP_KIND_COUNT (sizeof(STEP_KIND_NAMES) / sizeof(STEP_KIND_NAMES[0]))

static const char *const STEP_KIND_NAMES[] = {
    [WORKOUT_STEP_NONE] = NULL,
    [WORKOUT_STEP_WARMUP] = "warmup",
    [WORKOUT_STEP_INTERVAL] = "interval",
    [WORKOUT_STEP_RECOVERY] = "recovery",
    [WORKOUT_STEP_REST] = "rest",
    [WORKOUT_STEP_COOLDOWN] = "cooldown",
};

static bool is_step_valid(const workout_step_t *step, int hr_max_bpm);
static uint32_t first_steps_duration_s(const workout_plan_t *plan, uint8_t count);

// Every step is checked before the sum, so the sum of valid steps cannot overflow
bool workout_plan_is_valid(const workout_plan_t *plan, int hr_max_bpm)
{
    if (plan->step_count == 0 || plan->step_count > WORKOUT_MAX_STEPS) return false;

    for (uint8_t i = 0; i < plan->step_count; i++) {
        if (!is_step_valid(&plan->steps[i], hr_max_bpm)) return false;
    }
    uint32_t duration_s = workout_plan_duration_s(plan);
    return duration_s >= MIN_DURATION_S && duration_s <= MAX_DURATION_S;
}

static bool is_step_valid(const workout_step_t *step, int hr_max_bpm)
{
    return step->hr_low >= 0 && step->hr_low < step->hr_high && step->hr_high <= hr_max_bpm &&
           step->duration_s >= MIN_STEP_DURATION_S && step->duration_s <= MAX_DURATION_S;
}

uint32_t workout_plan_duration_s(const workout_plan_t *plan)
{
    return first_steps_duration_s(plan, plan->step_count);
}

uint32_t workout_plan_step_end_s(const workout_plan_t *plan, uint8_t step_index)
{
    return first_steps_duration_s(plan, step_index + 1);
}

static uint32_t first_steps_duration_s(const workout_plan_t *plan, uint8_t count)
{
    uint32_t duration_s = 0;
    for (uint8_t i = 0; i < count; i++) {
        duration_s += (uint32_t)plan->steps[i].duration_s;
    }
    return duration_s;
}

const char *workout_step_kind_name(workout_step_kind_t kind)
{
    return (size_t)kind < STEP_KIND_COUNT ? STEP_KIND_NAMES[kind] : NULL;
}

workout_step_kind_t workout_step_kind_from_name(const char *name)
{
    for (size_t kind = WORKOUT_STEP_NONE + 1; kind < STEP_KIND_COUNT; kind++) {
        if (strcmp(name, STEP_KIND_NAMES[kind]) == 0) return (workout_step_kind_t)kind;
    }
    return WORKOUT_STEP_NONE;
}

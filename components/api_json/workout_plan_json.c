#include "workout_plan_json.h"
#include <string.h>
#include "cJSON.h"
#include "json_integer.h"

static bool read_plan(const cJSON *json, workout_plan_t *plan);
static bool read_step(const cJSON *json, workout_step_t *step);
static bool read_integer(const cJSON *json, const char *key, int *value);

bool workout_plan_json_parse(const char *text, size_t length, workout_plan_t *plan)
{
    // cJSON stops at the first NUL and would accept a body with anything after it
    if (strlen(text) != length) return false;

    cJSON *json = cJSON_ParseWithOpts(text, NULL, true);
    bool parsed = read_plan(json, plan);
    cJSON_Delete(json);
    return parsed;
}

static bool read_plan(const cJSON *json, workout_plan_t *plan)
{
    memset(plan, 0, sizeof(*plan));
    plan->jump = WORKOUT_JUMP_BOOST;

    const cJSON *steps = cJSON_GetObjectItemCaseSensitive(json, "steps");
    if (!cJSON_IsArray(steps) || cJSON_GetArraySize(steps) == 0) return false;

    const cJSON *item;
    cJSON_ArrayForEach(item, steps) {
        if (plan->step_count == WORKOUT_MAX_STEPS) return false;
        if (!read_step(item, &plan->steps[plan->step_count])) return false;
        plan->step_count++;
    }
    return true;
}

// Groups are not supported yet: running one as a single step would be a different workout
static bool read_step(const cJSON *json, workout_step_t *step)
{
    if (cJSON_GetObjectItemCaseSensitive(json, "repeat")) return false;

    return read_integer(json, "hr_low", &step->hr_low)
        && read_integer(json, "hr_high", &step->hr_high)
        && read_integer(json, "duration_s", &step->duration_s);
}

static bool read_integer(const cJSON *json, const char *key, int *value)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, key);
    if (!json_is_integer(item)) return false;
    *value = item->valueint;
    return true;
}

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include "api_json.h"

// 16 hex digits and the terminator
#define WORKOUT_ID_TEXT_SIZE 17

static bool add_workout_id(cJSON *obj, uint64_t workout_id);
static bool add_workout_name(cJSON *obj, const char *name);
static bool add_workout_fields(cJSON *obj, const workout_status_t *status);
static bool add_idle_workout_fields(cJSON *obj);
static bool add_repeat_fields(cJSON *obj, const workout_status_t *status);
static bool add_next_step_fields(cJSON *obj, const workout_status_t *status);
static bool add_null_next_step_fields(cJSON *obj);

cJSON *api_json_workout(const workout_status_t *status, uint64_t workout_id, unsigned trace_rows)
{
    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddStringToObject(obj, "state", workout_state_name(status->state))
        || !add_workout_id(obj, workout_id)
        || !add_workout_name(obj, status->name)
        || !add_workout_fields(obj, status)
        || !cJSON_AddNumberToObject(obj, "trace_rows", trace_rows)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

// Text, not a number: a JSON number holds only 53 bits exactly
static bool add_workout_id(cJSON *obj, uint64_t workout_id)
{
    if (workout_id == 0) return cJSON_AddNullToObject(obj, "id");

    char text[WORKOUT_ID_TEXT_SIZE];
    snprintf(text, sizeof(text), "%016" PRIx64, workout_id);
    return cJSON_AddStringToObject(obj, "id", text);
}

static bool add_workout_name(cJSON *obj, const char *name)
{
    if (name[0] == '\0') return cJSON_AddNullToObject(obj, "name");

    return cJSON_AddStringToObject(obj, "name", name);
}

// An idle workout has no zone, time, target or step yet, so the panel gets nulls
static bool add_workout_fields(cJSON *obj, const workout_status_t *status)
{
    if (status->state == WORKOUT_IDLE) return add_idle_workout_fields(obj);

    return cJSON_AddNumberToObject(obj, "hr_low", status->hr_low)
        && cJSON_AddNumberToObject(obj, "hr_high", status->hr_high)
        && cJSON_AddNumberToObject(obj, "remaining_s", status->remaining_s)
        && cJSON_AddNumberToObject(obj, "duration_s", status->duration_s)
        && cJSON_AddNumberToObject(obj, "distance_m", status->distance_m)
        && (status->has_target
            ? cJSON_AddNumberToObject(obj, "target_kmh", round((double)status->target_kmh * 10.0) / 10.0)
            : cJSON_AddNullToObject(obj, "target_kmh"))
        && cJSON_AddNumberToObject(obj, "step", status->step)
        && cJSON_AddNumberToObject(obj, "step_count", status->step_count)
        && add_repeat_fields(obj, status)
        && cJSON_AddNumberToObject(obj, "step_remaining_s", status->step_remaining_s)
        && add_next_step_fields(obj, status);
}

static bool add_idle_workout_fields(cJSON *obj)
{
    return cJSON_AddNullToObject(obj, "hr_low")
        && cJSON_AddNullToObject(obj, "hr_high")
        && cJSON_AddNullToObject(obj, "remaining_s")
        && cJSON_AddNullToObject(obj, "duration_s")
        && cJSON_AddNullToObject(obj, "distance_m")
        && cJSON_AddNullToObject(obj, "target_kmh")
        && cJSON_AddNullToObject(obj, "step")
        && cJSON_AddNullToObject(obj, "step_count")
        && cJSON_AddNullToObject(obj, "repeat")
        && cJSON_AddNullToObject(obj, "repeat_count")
        && cJSON_AddNullToObject(obj, "step_remaining_s")
        && add_null_next_step_fields(obj);
}

static bool add_repeat_fields(cJSON *obj, const workout_status_t *status)
{
    if (status->repeat_count == 0) {
        return cJSON_AddNullToObject(obj, "repeat")
            && cJSON_AddNullToObject(obj, "repeat_count");
    }
    return cJSON_AddNumberToObject(obj, "repeat", status->repeat)
        && cJSON_AddNumberToObject(obj, "repeat_count", status->repeat_count);
}

static bool add_next_step_fields(cJSON *obj, const workout_status_t *status)
{
    if (!status->has_next) return add_null_next_step_fields(obj);

    return cJSON_AddNumberToObject(obj, "next_hr_low", status->next_step.hr_low)
        && cJSON_AddNumberToObject(obj, "next_hr_high", status->next_step.hr_high)
        && cJSON_AddNumberToObject(obj, "next_duration_s", status->next_step.duration_s);
}

static bool add_null_next_step_fields(cJSON *obj)
{
    return cJSON_AddNullToObject(obj, "next_hr_low")
        && cJSON_AddNullToObject(obj, "next_hr_high")
        && cJSON_AddNullToObject(obj, "next_duration_s");
}

#include "workout_plan_json.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "json_integer.h"
#include "workout_id_text.h"

// cJSON parses recursively on the caller's stack; the web server has only 6 KB of it
#define MAX_NESTING_DEPTH 16
#define MAX_REPEAT 64

typedef struct {
    char *buf;
    size_t size;
    size_t length; // without the NUL
} json_text_t;

static bool is_nested_too_deep(const char *text);
static bool read_plan(const cJSON *json, workout_plan_t *plan);
static bool read_jump(const cJSON *json, workout_jump_mode_t *jump);
static void read_name(const cJSON *json, char name[WORKOUT_NAME_SIZE]);
static bool is_inside_utf8_character(char byte);
static const cJSON *get_steps(const cJSON *json);
static bool append_group(const cJSON *json, const cJSON *repeat, workout_plan_t *plan);
static bool append_step(const cJSON *json, workout_plan_t *plan);
static bool read_integer(const cJSON *json, const char *key, int *value);
static workout_step_kind_t read_kind(const cJSON *json);
static bool append_limits(json_text_t *json, const workout_limits_t *limits);
static bool append_step_text(json_text_t *json, const workout_step_t *step, float usual_speed_kmh);
static bool append_kind(json_text_t *json, uint8_t kind);
static bool append_usual_speed(json_text_t *json, float speed_kmh);
static bool append_speed(json_text_t *json, const char *key, float speed_kmh);
static bool append_text(json_text_t *json, const char *format, ...) __attribute__((format(printf, 2, 3)));

bool workout_plan_json_parse(const char *text, size_t length, workout_plan_t *plan)
{
    // cJSON stops at the first NUL and would accept a body with anything after it
    if (strlen(text) != length) return false;
    if (is_nested_too_deep(text)) return false;

    cJSON *json = cJSON_ParseWithOpts(text, NULL, true);
    bool parsed = read_plan(json, plan);
    cJSON_Delete(json);
    return parsed;
}

static bool is_nested_too_deep(const char *text)
{
    int depth = 0;
    bool in_string = false;
    for (const char *c = text; *c != '\0'; c++) {
        if (*c == '"') {
            in_string = !in_string;
        } else if (in_string) {
            // Skips the escaped character, so \" does not end the string
            if (*c == '\\' && c[1] != '\0') c++;
        } else if (*c == '{' || *c == '[') {
            if (++depth > MAX_NESTING_DEPTH) return true;
        } else if (*c == '}' || *c == ']') {
            depth--;
        }
    }
    return false;
}

static bool read_plan(const cJSON *json, workout_plan_t *plan)
{
    memset(plan, 0, sizeof(*plan));
    if (!read_jump(json, &plan->jump)) return false;
    read_name(json, plan->name);

    const cJSON *steps = get_steps(json);
    if (!steps) return false;

    const cJSON *item;
    cJSON_ArrayForEach(item, steps) {
        const cJSON *repeat = cJSON_GetObjectItemCaseSensitive(item, "repeat");
        bool appended = repeat ? append_group(item, repeat, plan) : append_step(item, plan);
        if (!appended) return false;
    }
    return true;
}

static bool read_jump(const cJSON *json, workout_jump_mode_t *jump)
{
    *jump = WORKOUT_JUMP_BOOST;
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "jump");
    if (!item) return true;
    if (!cJSON_IsString(item)) return false;
    if (strcmp(item->valuestring, "boost") == 0) return true;
    if (strcmp(item->valuestring, "direct") != 0) return false;

    *jump = WORKOUT_JUMP_DIRECT;
    return true;
}

// The name is only a text to show, so a wrong one never rejects the workout: another type gives
// an empty name and a text that is too long is cut between characters
static void read_name(const cJSON *json, char name[WORKOUT_NAME_SIZE])
{
    name[0] = '\0';
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "name");
    if (!cJSON_IsString(item)) return;

    const char *text = item->valuestring;
    size_t length = strlen(text);
    if (length >= WORKOUT_NAME_SIZE) {
        length = WORKOUT_NAME_SIZE - 1;
        while (length > 0 && is_inside_utf8_character(text[length])) length--;
    }
    memcpy(name, text, length);
    name[length] = '\0';
}

// Every byte of a UTF-8 character after its first one has the form 10xxxxxx
static bool is_inside_utf8_character(char byte)
{
    return ((unsigned char)byte & 0xC0) == 0x80;
}

// NULL when "steps" is missing, not a list or empty
static const cJSON *get_steps(const cJSON *json)
{
    const cJSON *steps = cJSON_GetObjectItemCaseSensitive(json, "steps");
    return cJSON_IsArray(steps) && cJSON_GetArraySize(steps) > 0 ? steps : NULL;
}

static bool append_group(const cJSON *json, const cJSON *repeat, workout_plan_t *plan)
{
    if (!json_is_integer(repeat) || repeat->valueint < 1 || repeat->valueint > MAX_REPEAT) return false;

    const cJSON *steps = get_steps(json);
    if (!steps) return false;

    for (int repetition = 1; repetition <= repeat->valueint; repetition++) {
        const cJSON *item;
        cJSON_ArrayForEach(item, steps) {
            // A group inside a group
            if (cJSON_GetObjectItemCaseSensitive(item, "repeat")) return false;
            if (!append_step(item, plan)) return false;

            workout_step_t *step = &plan->steps[plan->step_count - 1];
            step->repeat = (uint8_t)repetition;
            step->repeat_count = (uint8_t)repeat->valueint;
        }
    }
    return true;
}

static bool append_step(const cJSON *json, workout_plan_t *plan)
{
    if (plan->step_count == WORKOUT_MAX_STEPS) return false;

    workout_step_t *step = &plan->steps[plan->step_count];
    if (!read_integer(json, "hr_low", &step->hr_low)
        || !read_integer(json, "hr_high", &step->hr_high)
        || !read_integer(json, "duration_s", &step->duration_s)) {
        return false;
    }
    step->kind = (uint8_t)read_kind(json);
    plan->step_count++;
    return true;
}

static bool read_integer(const cJSON *json, const char *key, int *value)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, key);
    if (!json_is_integer(item)) return false;
    *value = item->valueint;
    return true;
}

// Like the name, the kind is only shown, so a wrong one never rejects the workout
static workout_step_kind_t read_kind(const cJSON *json)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "kind");
    return cJSON_IsString(item) ? workout_step_kind_from_name(item->valuestring) : WORKOUT_STEP_NONE;
}

size_t workout_plan_json_write(const workout_started_plan_t *started,
                               uint64_t id, char *buf, size_t size)
{
    const workout_plan_t *plan = &started->plan;
    json_text_t json = { .buf = buf, .size = size };
    char id_text[WORKOUT_ID_TEXT_SIZE];
    write_workout_id_text(id, id_text);
    if (!append_text(&json, "{\"id\":\"%s\",", id_text)) return 0;
    if (!append_limits(&json, &started->limits)) return 0;
    if (!append_text(&json, "\"steps\":[")) return 0;

    for (int i = 0; i < plan->step_count; i++) {
        if (i > 0 && !append_text(&json, ",")) return 0;
        if (!append_step_text(&json, &plan->steps[i], started->usual_speeds_kmh[i])) return 0;
    }
    return append_text(&json, "]}") ? json.length : 0;
}

static bool append_limits(json_text_t *json, const workout_limits_t *limits)
{
    return append_speed(json, "speed_min_kmh", limits->speed_min_kmh)
        && append_text(json, ",")
        && append_speed(json, "speed_max_kmh", limits->speed_max_kmh)
        && append_text(json, ",");
}

static bool append_step_text(json_text_t *json, const workout_step_t *step, float usual_speed_kmh)
{
    return append_text(json, "{\"hr_low\":%d,\"hr_high\":%d,\"duration_s\":%d,",
                       step->hr_low, step->hr_high, step->duration_s)
        && append_kind(json, step->kind)
        && append_usual_speed(json, usual_speed_kmh)
        && append_text(json, "}");
}

static bool append_kind(json_text_t *json, uint8_t kind)
{
    const char *name = workout_step_kind_name((workout_step_kind_t)kind);
    return name ? append_text(json, "\"kind\":\"%s\",", name) : append_text(json, "\"kind\":null,");
}

static bool append_usual_speed(json_text_t *json, float speed_kmh)
{
    if (speed_kmh == 0) return append_text(json, "\"usual_speed_kmh\":null");

    return append_speed(json, "usual_speed_kmh", speed_kmh);
}

// Written as two integers, because printf may take heap memory for %f
static bool append_speed(json_text_t *json, const char *key, float speed_kmh)
{
    long tenths = lroundf(speed_kmh * 10);
    return append_text(json, "\"%s\":%ld.%ld", key, tenths / 10, tenths % 10);
}

// false when the text does not fit; the buffer then holds only a part of it
static bool append_text(json_text_t *json, const char *format, ...)
{
    size_t space = json->size - json->length;
    va_list arguments;
    va_start(arguments, format);
    int length = vsnprintf(json->buf + json->length, space, format, arguments);
    va_end(arguments);
    if (length < 0 || (size_t)length >= space) return false;

    json->length += (size_t)length;
    return true;
}

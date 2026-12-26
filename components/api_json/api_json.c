#include "api_json.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "json_integer.h"

static bool add_workout_fields(cJSON *obj, const workout_status_t *status);
static bool add_idle_workout_fields(cJSON *obj);
static bool add_repeat_fields(cJSON *obj, const workout_status_t *status);
static bool add_next_step_fields(cJSON *obj, const workout_status_t *status);
static bool add_null_next_step_fields(cJSON *obj);
static bool add_live_fields(cJSON *obj, const api_status_t *status);
static bool add_connection_fields(cJSON *obj, const api_status_t *status);
static bool add_config_fields(cJSON *obj, const treadlink_config_t *config);
static cJSON *append_or_drop(cJSON *array, cJSON *item);
static cJSON *scan_entry_to_json(const api_scan_entry_t *entry);
static cJSON *log_entry_to_json(const event_log_entry_t *entry);
static bool add_rounded(cJSON *obj, const char *name, float value, double scale);
static bool read_limits(const cJSON *json, settings_update_t *update);
static bool is_number_or_absent(const cJSON *json, const char *key);
static void read_settings(const cJSON *json, settings_update_t *update);
static void read_wifi_mode(const cJSON *json, settings_update_t *update);
static bool read_float(const cJSON *json, const char *key, float *value);
static bool read_bool(const cJSON *json, const char *key, bool *value);
static bool read_string(const cJSON *json, const char *key, char *buf, size_t size);

cJSON *api_json_control_status(bool has_control, bool connected)
{
    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddBoolToObject(obj, "has_control", has_control)
        || !cJSON_AddBoolToObject(obj, "connected", connected)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

cJSON *api_json_workout(const workout_status_t *status, unsigned trace_rows)
{
    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddStringToObject(obj, "state", workout_state_name(status->state))
        || !add_workout_fields(obj, status)
        || !cJSON_AddNumberToObject(obj, "trace_rows", trace_rows)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

cJSON *api_json_status(const api_status_t *status, cJSON *workout)
{
    if (!workout) return NULL;

    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddStringToObject(obj, "version", status->version)
        || !cJSON_AddBoolToObject(obj, "treadmill_connected", status->treadmill_connected)
        || !cJSON_AddBoolToObject(obj, "garmin_connected", status->garmin_connected)
        || !add_live_fields(obj, status)
        || !add_connection_fields(obj, status)
        || !cJSON_AddItemToObject(obj, "workout", workout)) {
        cJSON_Delete(workout);
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

cJSON *api_json_config(const treadlink_config_t *config, bool ota_token_set)
{
    cJSON *obj = cJSON_CreateObject();
    if (!add_config_fields(obj, config)
        || !cJSON_AddBoolToObject(obj, "ota_token_set", ota_token_set)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

bool api_json_config_update(const cJSON *json, settings_update_t *update)
{
    memset(update, 0, sizeof(*update));
    if (!read_limits(json, update)) return false;

    read_settings(json, update);
    read_string(json, "ota_token", update->ota_token, sizeof(update->ota_token));
    read_string(json, "ota_token_current", update->ota_token_current, sizeof(update->ota_token_current));
    update->ota_disable = cJSON_IsTrue(cJSON_GetObjectItem(json, "ota_disable"));
    return true;
}

cJSON *api_json_scan_results(const api_scan_entry_t *entries, size_t count)
{
    cJSON *array = cJSON_CreateArray();
    for (size_t i = 0; i < count && array; i++) {
        array = append_or_drop(array, scan_entry_to_json(&entries[i]));
    }
    return array;
}

cJSON *api_json_log(const event_log_entry_t *entries, size_t count)
{
    cJSON *array = cJSON_CreateArray();
    for (size_t i = 0; i < count && array; i++) {
        array = append_or_drop(array, log_entry_to_json(&entries[i]));
    }
    return array;
}

// An idle workout has no zone, time, target or step yet, so the panel gets nulls
static bool add_workout_fields(cJSON *obj, const workout_status_t *status)
{
    if (status->state == WORKOUT_IDLE) return add_idle_workout_fields(obj);

    return cJSON_AddNumberToObject(obj, "hr_low", status->hr_low)
        && cJSON_AddNumberToObject(obj, "hr_high", status->hr_high)
        && cJSON_AddNumberToObject(obj, "remaining_s", status->remaining_s)
        && (status->has_target
            ? add_rounded(obj, "target_kmh", status->target_kmh, 10.0)
            : cJSON_AddNullToObject(obj, "target_kmh") != NULL)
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

static bool add_live_fields(cJSON *obj, const api_status_t *status)
{
    return add_rounded(obj, "speed_kmh", status->speed_kmh, 100.0)
        && cJSON_AddNumberToObject(obj, "cadence_spm", status->cadence_spm)
        && cJSON_AddNumberToObject(obj, "distance_m", status->distance_m)
        && add_rounded(obj, "incline_pct", status->incline_pct, 10.0)
        && cJSON_AddNumberToObject(obj, "hr_bpm", status->hr_bpm)
        && cJSON_AddNumberToObject(obj, "elapsed_s", status->elapsed_s)
        && cJSON_AddBoolToObject(obj, "belt_stopped", status->belt_stopped)
        && cJSON_AddBoolToObject(obj, "speed_is_mph", status->speed_is_mph);
}

static const char *control_name(ftms_cp_control_t control)
{
    switch (control) {
    case FTMS_CP_UNSUPPORTED: return "unsupported";
    case FTMS_CP_REQUESTING: return "requesting";
    case FTMS_CP_GRANTED: return "granted";
    case FTMS_CP_DENIED: return "denied";
    }
    return "unsupported";
}

// retry_in_ms counts down only in DENIED; other states report 0
static uint32_t control_retry_s(const ftms_cp_status_t *control)
{
    return control->control == FTMS_CP_DENIED ? (control->retry_in_ms + 999) / 1000 : 0;
}

static bool add_connection_fields(cJSON *obj, const api_status_t *status)
{
    return cJSON_AddStringToObject(obj, "treadmill_name", status->treadmill_name)
        && cJSON_AddStringToObject(obj, "treadmill_addr", status->treadmill_addr)
        && cJSON_AddBoolToObject(obj, "has_control", status->control.control == FTMS_CP_GRANTED)
        && cJSON_AddStringToObject(obj, "control", control_name(status->control.control))
        && cJSON_AddNumberToObject(obj, "control_retry_s", control_retry_s(&status->control))
        && cJSON_AddBoolToObject(obj, "reconnecting", status->reconnecting)
        && cJSON_AddStringToObject(obj, "wifi_state", status->wifi_state)
        && cJSON_AddStringToObject(obj, "wifi_ssid", status->wifi_ssid);
}

static bool add_config_fields(cJSON *obj, const treadlink_config_t *config)
{
    return cJSON_AddStringToObject(obj, "treadmill_addr", config->treadmill_addr)
        && cJSON_AddStringToObject(obj, "treadmill_name", config->treadmill_name)
        && cJSON_AddBoolToObject(obj, "auto_connect", config->auto_connect)
        && add_rounded(obj, "cadence_factor", config->cadence_factor, 100.0)
        && add_rounded(obj, "cadence_offset", config->cadence_offset, 10.0)
        && cJSON_AddBoolToObject(obj, "speed_is_mph", config->speed_is_mph)
        && cJSON_AddNumberToObject(obj, "wifi_mode", config->wifi_mode)
        && cJSON_AddStringToObject(obj, "wifi_ssid", config->wifi_ssid)
        && add_rounded(obj, "speed_max_kmh", config->speed_max_kmh, 10.0)
        && add_rounded(obj, "speed_min_kmh", config->speed_min_kmh, 10.0)
        && cJSON_AddNumberToObject(obj, "hr_max_bpm", config->hr_max_bpm);
}

// Appends item to array; on a NULL item or failed append frees both and returns NULL
static cJSON *append_or_drop(cJSON *array, cJSON *item)
{
    if (!item || !cJSON_AddItemToArray(array, item)) {
        cJSON_Delete(item);
        cJSON_Delete(array);
        return NULL;
    }
    return array;
}

static cJSON *scan_entry_to_json(const api_scan_entry_t *entry)
{
    char addr_text[CONFIG_MAC_TEXT_SIZE];
    config_model_format_mac(entry->addr, addr_text);

    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddStringToObject(obj, "addr", addr_text)
        || !cJSON_AddNumberToObject(obj, "addr_type", entry->addr_type)
        || !cJSON_AddStringToObject(obj, "name", entry->name)
        || !cJSON_AddNumberToObject(obj, "rssi", entry->rssi)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

static cJSON *log_entry_to_json(const event_log_entry_t *entry)
{
    const char level_text[2] = {entry->level, '\0'};

    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddNumberToObject(obj, "id", entry->id)
        || !cJSON_AddStringToObject(obj, "level", level_text)
        || !cJSON_AddStringToObject(obj, "text", entry->text)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

// Rounds to the decimals of scale (100.0 -> 2), as the old "%.2f"/"%.1f" output did
static bool add_rounded(cJSON *obj, const char *name, float value, double scale)
{
    return cJSON_AddNumberToObject(obj, name, round((double)value * scale) / scale);
}

// false when a posted limit has the wrong type; a missing limit keeps the stored one
static bool read_limits(const cJSON *json, settings_update_t *update)
{
    const cJSON *hr_max = cJSON_GetObjectItem(json, "hr_max_bpm");
    if (!is_number_or_absent(json, "speed_max_kmh") || !is_number_or_absent(json, "speed_min_kmh")
        || (hr_max && !json_is_integer(hr_max))) {
        return false;
    }
    update->has_speed_max_kmh = read_float(json, "speed_max_kmh", &update->speed_max_kmh);
    update->has_speed_min_kmh = read_float(json, "speed_min_kmh", &update->speed_min_kmh);
    update->has_hr_max_bpm = hr_max != NULL;
    if (hr_max) update->hr_max_bpm = hr_max->valueint;
    return true;
}

static bool is_number_or_absent(const cJSON *json, const char *key)
{
    const cJSON *item = cJSON_GetObjectItem(json, key);
    return !item || cJSON_IsNumber(item);
}

// Fields with a wrong type are ignored, as if they were not posted
static void read_settings(const cJSON *json, settings_update_t *update)
{
    update->has_cadence_factor = read_float(json, "cadence_factor", &update->cadence_factor);
    update->has_cadence_offset = read_float(json, "cadence_offset", &update->cadence_offset);
    read_wifi_mode(json, update);
    update->has_wifi_ssid = read_string(json, "wifi_ssid", update->wifi_ssid, sizeof(update->wifi_ssid));
    update->has_wifi_pass = read_string(json, "wifi_pass", update->wifi_pass, sizeof(update->wifi_pass));
    update->has_auto_connect = read_bool(json, "auto_connect", &update->auto_connect);
    update->has_speed_is_mph = read_bool(json, "speed_is_mph", &update->speed_is_mph);
}

// A fractional mode becomes -1, so settings rejects it instead of rounding it to a valid one
static void read_wifi_mode(const cJSON *json, settings_update_t *update)
{
    const cJSON *item = cJSON_GetObjectItem(json, "wifi_mode");
    if (!cJSON_IsNumber(item)) return;
    update->has_wifi_mode = true;
    update->wifi_mode = json_is_integer(item) ? item->valueint : -1;
}

static bool read_float(const cJSON *json, const char *key, float *value)
{
    const cJSON *item = cJSON_GetObjectItem(json, key);
    if (!cJSON_IsNumber(item)) return false;
    *value = (float)item->valuedouble;
    return true;
}

static bool read_bool(const cJSON *json, const char *key, bool *value)
{
    const cJSON *item = cJSON_GetObjectItem(json, key);
    if (!cJSON_IsBool(item)) return false;
    *value = cJSON_IsTrue(item);
    return true;
}

// Truncates to buf; NUL-terminated
static bool read_string(const cJSON *json, const char *key, char *buf, size_t size)
{
    const cJSON *item = cJSON_GetObjectItem(json, key);
    if (!cJSON_IsString(item)) return false;
    snprintf(buf, size, "%s", item->valuestring);
    return true;
}

#include "api_json.h"
#include <math.h>

static bool add_workout_fields(cJSON *obj, const workout_status_t *status);
static bool add_live_fields(cJSON *obj, const api_status_t *status);
static bool add_connection_fields(cJSON *obj, const api_status_t *status);
static bool add_config_fields(cJSON *obj, const treadlink_config_t *config);
static cJSON *append_or_drop(cJSON *array, cJSON *item);
static cJSON *scan_entry_to_json(const api_scan_entry_t *entry);
static cJSON *log_entry_to_json(const event_log_entry_t *entry);
static bool add_rounded(cJSON *obj, const char *name, float value, double scale);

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

// An idle workout has no zone, time or target yet, so the panel gets nulls
static bool add_workout_fields(cJSON *obj, const workout_status_t *status)
{
    if (status->state == WORKOUT_IDLE) {
        return cJSON_AddNullToObject(obj, "hr_low")
            && cJSON_AddNullToObject(obj, "hr_high")
            && cJSON_AddNullToObject(obj, "remaining_s")
            && cJSON_AddNullToObject(obj, "target_kmh");
    }
    return cJSON_AddNumberToObject(obj, "hr_low", status->hr_low)
        && cJSON_AddNumberToObject(obj, "hr_high", status->hr_high)
        && cJSON_AddNumberToObject(obj, "remaining_s", status->remaining_s)
        && (status->has_target
            ? add_rounded(obj, "target_kmh", status->target_kmh, 10.0)
            : cJSON_AddNullToObject(obj, "target_kmh") != NULL);
}

static bool add_live_fields(cJSON *obj, const api_status_t *status)
{
    return add_rounded(obj, "speed_kmh", status->speed_kmh, 100.0)
        && cJSON_AddNumberToObject(obj, "cadence_spm", status->cadence_spm)
        && cJSON_AddNumberToObject(obj, "distance_m", status->distance_m)
        && add_rounded(obj, "incline_pct", status->incline_pct, 10.0)
        && cJSON_AddNumberToObject(obj, "hr_bpm", status->hr_bpm)
        && cJSON_AddNumberToObject(obj, "elapsed_s", status->elapsed_s)
        && cJSON_AddBoolToObject(obj, "speed_is_mph", status->speed_is_mph);
}

static bool add_connection_fields(cJSON *obj, const api_status_t *status)
{
    return cJSON_AddStringToObject(obj, "treadmill_name", status->treadmill_name)
        && cJSON_AddStringToObject(obj, "treadmill_addr", status->treadmill_addr)
        && cJSON_AddBoolToObject(obj, "has_control", status->has_control)
        && cJSON_AddBoolToObject(obj, "reconnecting", status->reconnecting)
        && cJSON_AddNumberToObject(obj, "reconnect_attempts", status->reconnect_attempts);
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

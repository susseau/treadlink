#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
#include "config_model.h"
#include "settings_core.h"
#include "workout.h"

// Builds the JSON objects of the HTTP API from plain structs and parses the POST /api/config body.
// No ESP-IDF dependency; the caller owns the returned cJSON tree.

typedef struct {
    const char *version;
    bool treadmill_connected;
    bool garmin_connected;
    float speed_kmh;
    uint8_t cadence_spm;
    uint32_t distance_m;
    float incline_pct;
    uint8_t hr_bpm;
    uint16_t elapsed_s;
    bool speed_is_mph;
    const char *treadmill_name;
    const char *treadmill_addr;
    bool has_control;
    bool reconnecting;
    uint16_t reconnect_attempts;
} api_status_t;

// {"has_control":<bool>,"connected":<bool>}; NULL when out of memory
cJSON *api_json_control_status(bool has_control, bool connected);
// {"state":..., "hr_low", "hr_high", "remaining_s", "target_kmh", "trace_rows"}; NULL on OOM
cJSON *api_json_workout(const workout_status_t *status, unsigned trace_rows);
// Takes ownership of workout (attached under "workout"); NULL workout or OOM -> NULL
cJSON *api_json_status(const api_status_t *status, cJSON *workout);
// Panel settings; never contains wifi_pass; NULL when out of memory
cJSON *api_json_config(const treadlink_config_t *config, bool ota_token_set);
// Fills update from the POST /api/config body; false when a limit is malformed
// (speed_* not a number, hr_max_bpm not an integer) -> invalid_limits
bool api_json_config_update(const cJSON *json, settings_update_t *update);

typedef struct {
    uint8_t addr[6];      // NimBLE order, as in ftms_scan_result_t
    uint8_t addr_type;
    const char *name;
    int8_t rssi;
} api_scan_entry_t;

// [{"addr":"AA:..","addr_type":n,"name":"..","rssi":n}, ...]; NULL on OOM
cJSON *api_json_scan_results(const api_scan_entry_t *entries, size_t count);

#define API_LOG_TEXT_MAX 128

typedef struct {
    uint32_t id;
    char level;                    // 'I', 'W', 'E'
    char text[API_LOG_TEXT_MAX];   // NUL-terminated
} api_log_entry_t;

// [{"id":n,"level":"X","text":".."}, ...]; NULL on OOM
cJSON *api_json_log(const api_log_entry_t *entries, size_t count);

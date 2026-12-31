#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
#include "config_model.h"
#include "event_log_ring.h"
#include "ftms_cp.h"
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
    bool belt_stopped;
    bool speed_is_mph;
    const char *treadmill_name;
    const char *treadmill_addr;
    ftms_cp_status_t control;
    bool reconnecting;
    const char *wifi_state;  // wifi_state_name()
    const char *wifi_ssid;   // "" in AP mode
} api_status_t;

// {"has_control":<bool>,"connected":<bool>}; NULL when out of memory
cJSON *api_json_control_status(bool has_control, bool connected);
// {"state":..., "id", "name", "hr_low", "hr_high", "remaining_s", "duration_s", "distance_m",
// "target_kmh", "step", "step_count", "repeat", "repeat_count", "step_remaining_s", "next_hr_low",
// "next_hr_high", "next_duration_s", "trace_rows"}; NULL on OOM. "id" is workout_id as 16 lowercase
// hex digits, null for 0; "name" is null when empty
cJSON *api_json_workout(const workout_status_t *status, uint64_t workout_id, unsigned trace_rows);
// Takes ownership of workout (attached under "workout"); NULL workout or OOM -> NULL
cJSON *api_json_status(const api_status_t *status, cJSON *workout);
// Panel settings; never contains wifi_pass; garmin_url "" = no address; NULL when out of memory
cJSON *api_json_config(const treadlink_config_t *config, bool ota_token_set, const char *garmin_url);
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

// [{"id":n,"level":"X","text":".."}, ...]; NULL on OOM
cJSON *api_json_log(const event_log_entry_t *entries, size_t count);

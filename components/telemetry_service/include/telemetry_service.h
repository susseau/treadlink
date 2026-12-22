#pragma once

#include <stdbool.h>
#include "treadmill_telemetry.h"

// Firmware adapter of treadmill_telemetry (see treadmill_telemetry.h): one
// telemetry state behind a mutex, fed by the BLE task and the simulation and
// reconfigured by the HTTP task. Every function is thread-safe.

// Call after settings_init and before the HTTP server starts
void telemetry_service_init(void);
void telemetry_service_set_config(const treadlink_config_t *config);
telemetry_sample_t telemetry_service_on_ftms(const ftms_treadmill_data_t *ftms);
telemetry_sample_t telemetry_service_on_simulation(const ftms_treadmill_data_t *ftms);
telemetry_sample_t telemetry_service_last_sample(void);
void telemetry_service_forget_sample(void);
void telemetry_service_reset_distance(void);
bool telemetry_service_is_mph(void);
// Same conversion with the current config, under the service mutex
uint16_t telemetry_service_to_treadmill_units(float speed_kmh);

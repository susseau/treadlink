#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ftms_parse.h"
#include "config_model.h"

// Turns FTMS treadmill packets into km/h, distance and the RSC footpod values.
// No ESP-IDF dependency; the caller passes time in ms.

// The treadmill keeps sending its last speed after a stop; only its elapsed time freezes
#define TELEMETRY_BELT_STALL_MS 3000u

typedef struct {
    bool speed_is_mph;      // treadmill reports speed in 0.01 mph
    float cadence_factor;   // speed-to-cadence multiplier
    float cadence_offset;   // cadence base offset
} telemetry_config_t;

typedef struct {
    uint16_t speed_256ths_mps;
    uint8_t cadence_spm;
    uint32_t total_distance_dm;
    bool is_running;
} rsc_data_t;

typedef struct {
    float speed_kmh;
    uint32_t distance_m;
    float incline_pct;   // 0 when the treadmill does not report it
    uint8_t hr_bpm;      // 0 = no heart rate
    uint16_t elapsed_s;  // 0 when the treadmill does not report it
    // non-zero speed, but elapsed_s stalled; speed and rsc stay as reported, distance
    // integrated from speed stops growing
    bool belt_stopped;
    rsc_data_t rsc;
} telemetry_sample_t;

// Fields of both types below are private to treadmill_telemetry.c; the types are public only
// for static allocation.
typedef struct {
    float distance_m;
    bool has_odometer_reading;
    uint32_t last_odometer_m;
    bool has_last_update;
    uint32_t last_update_ms;
} distance_counter_t;

typedef struct {
    telemetry_config_t config;
    distance_counter_t treadmill_distance;
    distance_counter_t simulated_distance;
    bool has_belt_progress;
    uint16_t last_elapsed_s;
    uint32_t last_belt_progress_ms;
    bool belt_stopped;
    bool has_treadmill_packet;
    telemetry_sample_t last_sample;
} treadmill_telemetry_t;

// km/h -> 0.01 treadmill units (mph when treadmill_uses_mph), rounded to nearest;
// negative input gives 0. The only km/h -> treadmill unit conversion in firmware.
uint16_t telemetry_kmh_to_treadmill_units(float speed_kmh, bool treadmill_uses_mph);
telemetry_config_t telemetry_config_from(const treadlink_config_t *config);
void telemetry_init(treadmill_telemetry_t *t, const telemetry_config_t *config);
void telemetry_set_config(treadmill_telemetry_t *t, const telemetry_config_t *config);
// Starts both distances from zero for a new treadmill session; the config stays
void telemetry_reset_distance(treadmill_telemetry_t *t);
telemetry_sample_t telemetry_update(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                                    uint32_t now_ms);
// Same calculation as telemetry_update. The sample distance is treadmill plus simulated metres;
// the simulated ones are counted apart, so telemetry_update never reports them. The result
// becomes the last sample only after a treadmill packet, so a new connection never starts with
// simulated values
telemetry_sample_t telemetry_simulate(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                                      uint32_t now_ms);
// Zero until the first treadmill packet after telemetry_init or telemetry_forget_sample
telemetry_sample_t telemetry_last_sample(const treadmill_telemetry_t *t);
// Clears the last sample and belt stop tracking when the link is lost; the distance goes on
void telemetry_forget_sample(treadmill_telemetry_t *t);

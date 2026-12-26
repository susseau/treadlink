#include "treadmill_telemetry.h"

#define MPH_TO_KMH 1.60934f
#define RUNNING_THRESHOLD_KMH 6.0f
#define MOVING_THRESHOLD_KMH 0.1f
#define MOVING_THRESHOLD_MPS 0.01f
#define MAX_CADENCE_SPM 254.0f
// A longer gap between packets (lost link, paused stream) is not integrated
#define MAX_INTEGRATION_GAP_S 5.0f

static float convert_speed_to_kmh(const telemetry_config_t *config, uint16_t speed_001)
{
    float speed = speed_001 / 100.0f;
    return config->speed_is_mph ? speed * MPH_TO_KMH : speed;
}

static uint8_t estimate_cadence(const telemetry_config_t *config, float speed_kmh)
{
    if (speed_kmh <= MOVING_THRESHOLD_KMH) return 0;
    float cadence = speed_kmh * config->cadence_factor + config->cadence_offset;
    if (cadence < 0.0f) cadence = 0.0f;
    if (cadence > MAX_CADENCE_SPM) cadence = MAX_CADENCE_SPM;
    return (uint8_t)cadence;
}

// Without an odometer the distance is speed integrated over time; pauses do not count
static void integrate_distance(treadmill_telemetry_t *t, float speed_mps, uint32_t now_ms)
{
    if (speed_mps <= MOVING_THRESHOLD_MPS) {
        t->has_last_update = false;
        return;
    }
    if (t->has_last_update) {
        float dt_s = (now_ms - t->last_update_ms) / 1000.0f;
        if (dt_s > 0.0f && dt_s < MAX_INTEGRATION_GAP_S) {
            t->distance_m += speed_mps * dt_s;
        }
    }
    t->has_last_update = true;
    t->last_update_ms = now_ms;
}

// The watch needs a distance that never drops: an odometer reset on the treadmill
// (reading lower than the last one) only adds the new reading
static void add_odometer_reading(treadmill_telemetry_t *t, uint32_t odometer_m)
{
    if (!t->has_odometer_reading) {
        if (odometer_m > t->distance_m) t->distance_m = (float)odometer_m;
    } else if (odometer_m >= t->last_odometer_m) {
        t->distance_m += (float)(odometer_m - t->last_odometer_m);
    } else {
        t->distance_m += (float)odometer_m;
    }
    t->has_odometer_reading = true;
    t->last_odometer_m = odometer_m;
    // Integration restarts from the next packet, so odometer time is not counted twice
    t->has_last_update = false;
}

static void update_distance(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                            float speed_mps, uint32_t now_ms)
{
    if (ftms->has_distance && ftms->total_distance_m > 0) {
        add_odometer_reading(t, ftms->total_distance_m);
        return;
    }
    t->has_odometer_reading = false;
    integrate_distance(t, speed_mps, now_ms);
}

uint16_t telemetry_kmh_to_treadmill_units(float speed_kmh, bool treadmill_uses_mph)
{
    if (speed_kmh <= 0.0f) return 0;

    float speed = treadmill_uses_mph ? speed_kmh / MPH_TO_KMH : speed_kmh;
    float units = speed * 100.0f + 0.5f;
    // Casting a float above the uint16_t range is undefined behaviour
    if (units >= (float)UINT16_MAX) return UINT16_MAX;
    return (uint16_t)units;
}

telemetry_config_t telemetry_config_from(const treadlink_config_t *config)
{
    return (telemetry_config_t){
        .speed_is_mph = config->speed_is_mph,
        .cadence_factor = config->cadence_factor,
        .cadence_offset = config->cadence_offset,
    };
}

void telemetry_init(treadmill_telemetry_t *t, const telemetry_config_t *config)
{
    *t = (treadmill_telemetry_t){ .config = *config };
}

void telemetry_reset_distance(treadmill_telemetry_t *t)
{
    t->distance_m = 0.0f;
    t->has_odometer_reading = false;
    t->has_last_update = false;
}

void telemetry_set_config(treadmill_telemetry_t *t, const telemetry_config_t *config)
{
    t->config = *config;
}

static telemetry_sample_t advance_telemetry(treadmill_telemetry_t *t,
                                            const ftms_treadmill_data_t *ftms,
                                            bool belt_stopped, uint32_t now_ms)
{
    telemetry_sample_t sample = {0};
    sample.speed_kmh = convert_speed_to_kmh(&t->config, ftms->speed_001kmh);
    float speed_mps = sample.speed_kmh / 3.6f;

    sample.rsc.speed_256ths_mps = (uint16_t)(speed_mps * 256.0f);
    sample.rsc.is_running = sample.speed_kmh > RUNNING_THRESHOLD_KMH;
    sample.rsc.cadence_spm = estimate_cadence(&t->config, sample.speed_kmh);

    // A stopped belt still reports its last speed; integrating it would grow the distance
    update_distance(t, ftms, belt_stopped ? 0.0f : speed_mps, now_ms);
    sample.rsc.total_distance_dm = (uint32_t)(t->distance_m * 10.0f);
    sample.distance_m = sample.rsc.total_distance_dm / 10;

    sample.incline_pct = ftms->has_incline ? ftms->incline_01pct / 10.0f : 0.0f;
    sample.hr_bpm = ftms->has_hr ? ftms->hr_bpm : 0;
    sample.elapsed_s = ftms->has_elapsed ? ftms->elapsed_s : 0;
    return sample;
}

// A moving packet without elapsed time says nothing about the belt: its sample is not
// belt_stopped, but the remembered verdict stays and keeps the distance from growing
static bool track_belt_stopped(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                               uint32_t now_ms)
{
    if (!ftms->has_elapsed) {
        // Zero speed is a stop the treadmill reports itself; the stall is counted anew
        if (ftms->speed_001kmh == 0) {
            t->belt_stopped = false;
            t->has_belt_progress = false;
        }
        return false;
    }

    bool progressed = !t->has_belt_progress || ftms->speed_001kmh == 0 ||
                      ftms->elapsed_s != t->last_elapsed_s;
    if (progressed) {
        t->has_belt_progress = true;
        t->last_elapsed_s = ftms->elapsed_s;
        t->last_belt_progress_ms = now_ms;
    }
    t->belt_stopped = !progressed &&
                      now_ms - t->last_belt_progress_ms >= TELEMETRY_BELT_STALL_MS;
    return t->belt_stopped;
}

telemetry_sample_t telemetry_update(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                                    uint32_t now_ms)
{
    bool belt_stopped = track_belt_stopped(t, ftms, now_ms);
    t->last_sample = advance_telemetry(t, ftms, t->belt_stopped, now_ms);
    t->last_sample.belt_stopped = belt_stopped;
    t->has_treadmill_packet = true;
    return t->last_sample;
}

telemetry_sample_t telemetry_simulate(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                                      uint32_t now_ms)
{
    // A simulated speed is real movement, whatever the treadmill's last verdict was
    telemetry_sample_t sample = advance_telemetry(t, ftms, false, now_ms);
    if (t->has_treadmill_packet) t->last_sample = sample;
    return sample;
}

telemetry_sample_t telemetry_last_sample(const treadmill_telemetry_t *t)
{
    return t->last_sample;
}

void telemetry_forget_sample(treadmill_telemetry_t *t)
{
    t->last_sample = (telemetry_sample_t){0};
    t->has_belt_progress = false;
    t->belt_stopped = false;
    t->has_treadmill_packet = false;
}

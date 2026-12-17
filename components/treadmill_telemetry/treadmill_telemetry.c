#include "treadmill_telemetry.h"

#define MPH_TO_KMH 1.60934f
#define RUNNING_THRESHOLD_KMH 6.0f
#define MOVING_THRESHOLD_KMH 0.1f
#define MOVING_THRESHOLD_MPS 0.01f
#define MAX_CADENCE_SPM 254.0f
// A longer gap between packets (lost link, paused stream) is not integrated
#define MAX_INTEGRATION_GAP_S 5.0f

static float speed_kmh_from(const telemetry_config_t *config, uint16_t speed_001)
{
    float speed = speed_001 / 100.0f;
    return config->speed_is_mph ? speed * MPH_TO_KMH : speed;
}

static uint8_t cadence_from(const telemetry_config_t *config, float speed_kmh)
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
            // Whole decimetres only, kept from the old firmware until tl-2cm.6 Task 2
            t->distance_m += (uint32_t)(speed_mps * dt_s * 10.0f) / 10.0f;
        }
    }
    t->has_last_update = true;
    t->last_update_ms = now_ms;
}

static void update_distance(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                            float speed_mps, uint32_t now_ms)
{
    if (ftms->has_distance && ftms->total_distance_m > 0) {
        t->distance_m = (float)ftms->total_distance_m;
        return;
    }
    integrate_distance(t, speed_mps, now_ms);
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

void telemetry_set_config(treadmill_telemetry_t *t, const telemetry_config_t *config)
{
    t->config = *config;
}

telemetry_sample_t telemetry_update(treadmill_telemetry_t *t, const ftms_treadmill_data_t *ftms,
                                    uint32_t now_ms)
{
    telemetry_sample_t sample = {0};
    sample.speed_kmh = speed_kmh_from(&t->config, ftms->speed_001kmh);
    float speed_mps = sample.speed_kmh / 3.6f;

    sample.rsc.speed_256ths_mps = (uint16_t)(speed_mps * 256.0f);
    sample.rsc.is_running = sample.speed_kmh > RUNNING_THRESHOLD_KMH;
    sample.rsc.cadence_spm = cadence_from(&t->config, sample.speed_kmh);

    update_distance(t, ftms, speed_mps, now_ms);
    // Rounded: the sum of whole decimetres in float lands a hair below the integer
    sample.rsc.total_distance_dm = (uint32_t)(t->distance_m * 10.0f + 0.5f);
    sample.distance_m = sample.rsc.total_distance_dm / 10;

    sample.incline_pct = ftms->has_incline ? ftms->incline_01pct / 10.0f : 0.0f;
    sample.hr_bpm = ftms->has_hr ? ftms->hr_bpm : 0;
    sample.elapsed_s = ftms->has_elapsed ? ftms->elapsed_s : 0;
    return sample;
}

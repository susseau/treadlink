#pragma once

#include <stdbool.h>
#include <stdint.h>

// Runner on a treadmill for regulator tests: heart rate follows the speed with
// a first-order lag plus noise, the treadmill executes a speed command after a
// delay. Simulated time starts at 0 ms and is passed by the caller.

typedef struct {
    float hr_rest_bpm;          // 70
    float hr_per_kmh;           // 8  -> 127 bpm at ~7.1 km/h
    float tau_s;                // 45
    float noise_bpm;            // 2 (uniform +-)
    uint32_t treadmill_delay_ms;// 3000
    uint32_t seed;              // deterministic noise
} runner_sim_params_t;

// Fields are private to runner_sim.c; the type is public only for static allocation.
typedef struct {
    runner_sim_params_t params;
    uint32_t now_ms;
    float speed_kmh;
    float true_hr_bpm;
    uint8_t measured_hr_bpm;
    uint32_t noise_state;
    bool command_pending;
    float pending_speed_kmh;
    uint32_t pending_due_ms;
} runner_sim_t;

void runner_sim_init(runner_sim_t *sim, const runner_sim_params_t *p, float start_kmh, float start_hr_bpm);
void runner_sim_command(runner_sim_t *sim, float speed_kmh, uint32_t now_ms);
void runner_sim_advance(runner_sim_t *sim, uint32_t now_ms);
float runner_sim_speed_kmh(const runner_sim_t *sim);
uint8_t runner_sim_hr_bpm(const runner_sim_t *sim);

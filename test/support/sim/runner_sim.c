#include "runner_sim.h"
#include <math.h>
#include <string.h>

static void settle_hr_until(runner_sim_t *sim, uint32_t until_ms);
static bool is_reading_due(const runner_sim_t *sim);
static void measure_hr(runner_sim_t *sim);
static float next_noise_bpm(runner_sim_t *sim);

void runner_sim_init(runner_sim_t *sim, const runner_sim_params_t *p, float start_kmh, float start_hr_bpm)
{
    memset(sim, 0, sizeof(*sim));
    sim->params = *p;
    sim->speed_kmh = start_kmh;
    sim->true_hr_bpm = start_hr_bpm;
    sim->measured_hr_bpm = (uint8_t)lroundf(start_hr_bpm);
    sim->noise_state = p->seed;
}

void runner_sim_command(runner_sim_t *sim, float speed_kmh, uint32_t now_ms)
{
    sim->command_pending = true;
    sim->pending_speed_kmh = speed_kmh;
    sim->pending_due_ms = now_ms + sim->params.treadmill_delay_ms;
}

void runner_sim_advance(runner_sim_t *sim, uint32_t now_ms)
{
    if (sim->command_pending && sim->pending_due_ms <= now_ms) {
        settle_hr_until(sim, sim->pending_due_ms);
        sim->speed_kmh = sim->pending_speed_kmh;
        sim->command_pending = false;
    }
    settle_hr_until(sim, now_ms);
    if (is_reading_due(sim)) {
        measure_hr(sim);
    }
}

float runner_sim_speed_kmh(const runner_sim_t *sim)
{
    return sim->speed_kmh;
}

uint8_t runner_sim_hr_bpm(const runner_sim_t *sim)
{
    return sim->measured_hr_bpm;
}

// First-order lag towards the heart rate the current speed leads to
static void settle_hr_until(runner_sim_t *sim, uint32_t until_ms)
{
    float elapsed_s = (float)(until_ms - sim->now_ms) / 1000.0f;
    float steady_hr_bpm = sim->params.hr_rest_bpm + sim->params.hr_per_kmh * sim->speed_kmh;
    float tau_s = steady_hr_bpm > sim->true_hr_bpm ? sim->params.tau_rise_s : sim->params.tau_fall_s;
    sim->true_hr_bpm += (steady_hr_bpm - sim->true_hr_bpm) * (1.0f - expf(-elapsed_s / tau_s));
    sim->now_ms = until_ms;
}

static bool is_reading_due(const runner_sim_t *sim)
{
    return !sim->has_measurement || sim->now_ms - sim->measured_at_ms >= sim->params.hr_refresh_ms;
}

static void measure_hr(runner_sim_t *sim)
{
    sim->measured_hr_bpm = (uint8_t)lroundf(sim->true_hr_bpm + next_noise_bpm(sim));
    sim->measured_at_ms = sim->now_ms;
    sim->has_measurement = true;
}

// Own linear congruential generator: the same seed gives the same run on every platform
static float next_noise_bpm(runner_sim_t *sim)
{
    sim->noise_state = sim->noise_state * 1664525u + 1013904223u;
    float unit = (float)(sim->noise_state >> 8) / (float)(1u << 24);
    return (2.0f * unit - 1.0f) * sim->params.noise_bpm;
}

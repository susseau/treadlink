#include "speed_jump.h"
#include <math.h>
#include "hr_regulator.h"

#define APPROACH_MS 60000
#define SETTLING_MS 15000
// Heart rate change expected from 1 km/h of speed
#define BPM_PER_KMH 5.0f
#define BOOST_FACTOR 1.5f
// The real heart rate change per km/h differs between runs several times over, so a full
// estimated jump can overshoot the range for minutes; the regulator adds the missing speed
#define MAX_ESTIMATED_RISE_KMH 1.0f

static float wanted_speed_kmh(const speed_jump_start_t *start);
static speed_jump_stage_t first_stage(const speed_jump_start_t *start, float target_kmh);
static bool is_approach_over(const speed_jump_t *jump, const speed_jump_cycle_t *cycle);
static bool start_settling(speed_jump_t *jump, uint32_t now_ms);

// The boost counts from the target already rounded and limited, not from the raw speed
void speed_jump_start(speed_jump_t *jump, const speed_jump_start_t *start,
                      uint32_t now_ms)
{
    hr_reg_speed_limits_t limits = { .min_kmh = start->speed_min_kmh, .max_kmh = start->speed_max_kmh };
    float target_kmh = hr_reg_round_speed(wanted_speed_kmh(start), limits);
    float current_kmh = start->current.speed_kmh;

    *jump = (speed_jump_t){
        .stage = first_stage(start, target_kmh),
        .stage_since_ms = now_ms,
        .center_bpm = start->center_bpm,
        .started_below_center = start->current.hr_bpm < start->center_bpm,
        .boost_kmh = hr_reg_round_speed(current_kmh + BOOST_FACTOR * (target_kmh - current_kmh), limits),
        .target_kmh = target_kmh,
    };
}

static float wanted_speed_kmh(const speed_jump_start_t *start)
{
    float speed_kmh = speed_jump_speed_at(start->reference, start->center_bpm);
    if (!start->is_estimated) return speed_kmh;

    return fminf(speed_kmh, start->current.speed_kmh + MAX_ESTIMATED_RISE_KMH);
}

float speed_jump_speed_at(speed_point_t reference, float hr_bpm)
{
    return reference.speed_kmh + (hr_bpm - reference.hr_bpm) / BPM_PER_KMH;
}

// Without a distance to the center there is nothing to approach
static speed_jump_stage_t first_stage(const speed_jump_start_t *start, float target_kmh)
{
    float hr_bpm = start->current.hr_bpm;
    if (hr_bpm == start->center_bpm) return SPEED_JUMP_STAGE_SETTLING;

    bool goes_up = target_kmh > start->current.speed_kmh;
    bool boosts = start->allows_boost && !start->is_estimated && goes_up && hr_bpm < start->center_bpm;
    return boosts ? SPEED_JUMP_STAGE_BOOST_APPROACH : SPEED_JUMP_STAGE_TARGET_APPROACH;
}

bool speed_jump_advance(speed_jump_t *jump, const speed_jump_cycle_t *cycle)
{
    switch (jump->stage) {
    case SPEED_JUMP_STAGE_OFF:
        return false;
    case SPEED_JUMP_STAGE_BOOST_APPROACH:
    case SPEED_JUMP_STAGE_TARGET_APPROACH:
        return is_approach_over(jump, cycle) && start_settling(jump, cycle->now_ms);
    case SPEED_JUMP_STAGE_SETTLING:
        if (cycle->now_ms - jump->stage_since_ms >= SETTLING_MS) speed_jump_cancel(jump);
        return false;
    }
    return false;
}

// A missing average does not stop the clock: the approach then ends on time alone
static bool is_approach_over(const speed_jump_t *jump, const speed_jump_cycle_t *cycle)
{
    if (cycle->now_ms - jump->stage_since_ms >= APPROACH_MS) return true;
    if (!cycle->has_average) return false;

    return jump->started_below_center ? cycle->average_bpm >= jump->center_bpm
                                      : cycle->average_bpm <= jump->center_bpm;
}

// true when settling commands another speed than the approach did
static bool start_settling(speed_jump_t *jump, uint32_t now_ms)
{
    float approach_kmh = speed_jump_speed_kmh(jump);
    jump->stage = SPEED_JUMP_STAGE_SETTLING;
    jump->stage_since_ms = now_ms;
    return approach_kmh != jump->target_kmh;
}

void speed_jump_cancel(speed_jump_t *jump)
{
    jump->stage = SPEED_JUMP_STAGE_OFF;
}

speed_jump_phase_t speed_jump_phase(const speed_jump_t *jump)
{
    switch (jump->stage) {
    case SPEED_JUMP_STAGE_OFF: return SPEED_JUMP_OFF;
    case SPEED_JUMP_STAGE_BOOST_APPROACH: return SPEED_JUMP_BOOST;
    case SPEED_JUMP_STAGE_TARGET_APPROACH: return SPEED_JUMP_TARGET;
    case SPEED_JUMP_STAGE_SETTLING: return SPEED_JUMP_TARGET;
    }
    return SPEED_JUMP_OFF;
}

float speed_jump_speed_kmh(const speed_jump_t *jump)
{
    return jump->stage == SPEED_JUMP_STAGE_BOOST_APPROACH ? jump->boost_kmh : jump->target_kmh;
}

float speed_jump_target_kmh(const speed_jump_t *jump)
{
    return jump->target_kmh;
}

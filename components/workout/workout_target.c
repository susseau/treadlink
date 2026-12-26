#include "workout_target.h"
#include <math.h>

#define COMMAND_LAG_MS 30000

static void set_commanded_target(workout_t *w, float speed_kmh);
static void note_superseded_command(workout_t *w, float newest_kmh);

// Until the treadmill confirms a new target, a different telemetry speed is its lag
void workout_set_target(workout_t *w, float speed_kmh)
{
    w->target_kmh = speed_kmh;
    w->has_target = true;
    w->target_confirmed = false;
}

void workout_regulate_speed(workout_t *w, float speed_kmh)
{
    set_commanded_target(w, speed_kmh);
    w->io.regulate_speed(speed_kmh, w->io.ctx);
}

void workout_protect_speed(workout_t *w, float speed_kmh)
{
    set_commanded_target(w, speed_kmh);
    w->io.protect_speed(speed_kmh, w->io.ctx);
}

static void set_commanded_target(workout_t *w, float speed_kmh)
{
    note_superseded_command(w, speed_kmh);
    workout_set_target(w, speed_kmh);
}

static void note_superseded_command(workout_t *w, float newest_kmh)
{
    if (!w->has_target || w->target_confirmed || w->target_kmh == newest_kmh) return;

    w->command_lag = (command_lag_t){
        .active = true,
        .awaited_kmh = w->target_kmh,
        .newest_kmh = newest_kmh,
        .since_ms = w->telemetry_ms,
    };
}

// The regulator starts from the speed the console reports, so no command goes
void workout_adopt_console_speed(workout_t *w)
{
    workout_set_target(w, w->telemetry_kmh);
    w->target_confirmed = true;
    hr_reg_resync(&w->regulator);
}

// The belt passes through the speeds between its current target and the awaited command
bool workout_is_command_lag(const workout_t *w, float speed_kmh)
{
    const command_lag_t *lag = &w->command_lag;
    if (!lag->active || w->telemetry_ms - lag->since_ms >= COMMAND_LAG_MS) return false;

    float lowest_kmh = fminf(lag->awaited_kmh, w->target_kmh) - CONFIRM_TOLERANCE_KMH;
    float highest_kmh = fmaxf(lag->awaited_kmh, w->target_kmh) + CONFIRM_TOLERANCE_KMH;
    return speed_kmh >= lowest_kmh && speed_kmh <= highest_kmh;
}

// After the superseded command the treadmill still executes the newest one
void workout_note_belt_speed(workout_t *w, float speed_kmh)
{
    command_lag_t *lag = &w->command_lag;
    if (!lag->active || fabsf(speed_kmh - lag->awaited_kmh) > CONFIRM_TOLERANCE_KMH) return;

    if (lag->awaited_kmh == lag->newest_kmh) {
        workout_forget_superseded_command(w);
    } else {
        lag->awaited_kmh = lag->newest_kmh;
    }
}

void workout_forget_superseded_command(workout_t *w)
{
    w->command_lag.active = false;
}

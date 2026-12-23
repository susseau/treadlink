#include "workout_target.h"

// Until the treadmill confirms a new target, a different telemetry speed is its lag
void workout_set_target(workout_t *w, float speed_kmh)
{
    w->target_kmh = speed_kmh;
    w->has_target = true;
    w->target_confirmed = false;
}

void workout_command_speed(workout_t *w, float speed_kmh, bool safety)
{
    workout_set_target(w, speed_kmh);
    w->io.set_speed(speed_kmh, safety, w->io.ctx);
}

// The regulator starts from the speed the console reports, so no command goes
void workout_adopt_console_speed(workout_t *w)
{
    workout_set_target(w, w->telemetry_kmh);
    w->target_confirmed = true;
    hr_reg_resync(&w->regulator);
}

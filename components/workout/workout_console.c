#include "workout_console.h"
#include <math.h>
#include <stdio.h>
#include "workout_jump.h"
#include "workout_target.h"

#define MANUAL_CHANGE_KMH 0.3f
// Margin for the echo of the limit in mph mode, e.g. 6.84 mph = 11.008 km/h
#define MAX_SPEED_ECHO_KMH 0.05f
#define LOG_TEXT_SIZE 96

static void clamp_console_speed(workout_t *w, float speed_kmh);
static void follow_console_speed(workout_t *w, float speed_kmh);
static void confirm_or_adopt_speed(workout_t *w, float speed_kmh);
static void adopt_manual_change(workout_t *w, float speed_kmh);

void workout_console_watch(workout_t *w, float speed_kmh)
{
    if (speed_kmh > w->limits.speed_max_kmh + MAX_SPEED_ECHO_KMH) {
        clamp_console_speed(w, speed_kmh);
        return;
    }
    w->over_max_latched = false;
    // After the time is up nobody follows the target, so a console change is not reported
    if (w->state != WORKOUT_FINISHED) follow_console_speed(w, speed_kmh);
}

// One command per excursion above the maximum: the command queue repeats it until confirmed
static void clamp_console_speed(workout_t *w, float speed_kmh)
{
    if (w->over_max_latched) return;

    w->over_max_latched = true;
    workout_jump_cancel(w);
    workout_command_speed(w, w->limits.speed_max_kmh, true);
    // The regulator restarts from the clamped speed, not from its setpoint before the excursion
    hr_reg_resync(&w->regulator);

    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Prędkość z konsoli %.1f km/h ponad limitem — ustawiam %.1f km/h",
             (double)speed_kmh, (double)w->limits.speed_max_kmh);
    w->io.log('W', text, w->io.ctx);
}

static void follow_console_speed(workout_t *w, float speed_kmh)
{
    if (!w->has_target) return;

    confirm_or_adopt_speed(w, speed_kmh);
    // Last, because it moves the range the comparison judges the speed by
    workout_note_belt_speed(w, speed_kmh);
}

static void confirm_or_adopt_speed(workout_t *w, float speed_kmh)
{
    float distance_kmh = fabsf(speed_kmh - w->target_kmh);
    if (!w->target_confirmed) {
        w->target_confirmed = distance_kmh <= CONFIRM_TOLERANCE_KMH;
        return;
    }
    if (distance_kmh <= MANUAL_CHANGE_KMH) return;

    if (workout_is_command_lag(w, speed_kmh)) {
        workout_adopt_console_speed(w);
    } else {
        adopt_manual_change(w, speed_kmh);
    }
}

static void adopt_manual_change(workout_t *w, float speed_kmh)
{
    // After the user's decision old commands no longer explain a speed change
    workout_forget_superseded_command(w);
    workout_jump_cancel(w);
    workout_set_target(w, speed_kmh);
    hr_reg_resync(&w->regulator);

    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Ręczna zmiana prędkości: %.1f km/h", (double)speed_kmh);
    w->io.log('I', text, w->io.ctx);
}

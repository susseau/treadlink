#pragma once

#include <stdbool.h>
#include "workout.h"

// A telemetry speed this close to the target confirms it
#define CONFIRM_TOLERANCE_KMH 0.15f

// Target speed of a workout: the last commanded speed, or a console speed the
// workout adopted. Private to the component.

void workout_set_target(workout_t *w, float speed_kmh);
void workout_regulate_speed(workout_t *w, float speed_kmh);
void workout_protect_speed(workout_t *w, float speed_kmh);
void workout_adopt_console_speed(workout_t *w);
// true when the belt may still be executing a command superseded before it was confirmed
bool workout_is_command_lag(const workout_t *w, float speed_kmh);
void workout_note_belt_speed(workout_t *w, float speed_kmh);
void workout_forget_superseded_command(workout_t *w);

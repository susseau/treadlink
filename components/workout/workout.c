#include "workout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "workout_report.h"

#define HR_FRESH_MS 5000
#define HR_LOST_MS 15000
#define HR_HIGH_STOP_MS 60000
#define BELT_STOP_MS 10000
#define JUMP_CONFIRM_MS 30000
#define STOPPED_SPEED_KMH 0.05f
#define CONFIRM_TOLERANCE_KMH 0.15f
#define MANUAL_CHANGE_KMH 0.3f
// Margin for the echo of the limit in mph mode, e.g. 6.84 mph = 11.008 km/h
#define MAX_SPEED_ECHO_KMH 0.05f
#define LOG_TEXT_SIZE 96
#define TRACE_PERIOD_MS 5000

// Point the target speed of a jump is computed from, and where it comes from
typedef struct { speed_point_t point; const char *source; } jump_reference_t;

static void note_elapsed(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void enter_running(workout_t *w, uint32_t now_ms);
static void begin_step_point(workout_t *w);
static void adopt_console_speed(workout_t *w);
static void notify_lifecycle(workout_t *w, workout_lifecycle_t event);
static void end_workout(workout_t *w, workout_state_t state);
static void remember_step_points(workout_t *w);
static bool is_in_progress(workout_state_t state);
static void command_min_speed(workout_t *w);
static void command_safety_min_speed(workout_t *w);
static bool is_above_min_speed(const workout_t *w);
static void command_speed(workout_t *w, float speed_kmh, bool safety);
static void set_target(workout_t *w, float speed_kmh);
static void end_when_belt_stands_long(workout_t *w, uint32_t now_ms);
static void on_moving_belt_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void watch_console_speed(workout_t *w, float speed_kmh);
static void clamp_console_speed(workout_t *w, float speed_kmh);
static void follow_console_speed(workout_t *w, float speed_kmh);
static void adopt_manual_change(workout_t *w, float speed_kmh);
static void watch_hr(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void on_hr_above_max(workout_t *w, uint32_t now_ms);
static void on_hr_within_max(workout_t *w, uint32_t now_ms);
static void start_stop_timer(workout_t *w, uint32_t now_ms);
static void note_interruption(workout_t *w, uint32_t now_ms);
static bool is_belt_moving(const workout_t *w);
static void advance_step(workout_t *w, uint32_t now_ms);
static bool is_step_over(const workout_t *w, uint32_t now_ms);
static bool has_same_range(const workout_step_t *step, const workout_step_t *other);
static void start_jump(workout_t *w, uint32_t now_ms);
static float step_center_bpm(const workout_step_t *step);
static jump_reference_t jump_reference(const workout_t *w, speed_point_t current);
static void log_jump(workout_t *w, const char *source);
static void command_jump_speed(workout_t *w, uint32_t now_ms);
static void cancel_jump(workout_t *w);
static bool is_hr_lost(const workout_t *w, uint32_t now_ms);
static void on_hr_lost(workout_t *w);
static bool is_time_up(const workout_t *w, uint32_t now_ms);
static void finish(workout_t *w);
static void stop_belt(workout_t *w, uint32_t now_ms);
static void drive_speed(workout_t *w, uint32_t now_ms);
static bool is_jump_confirmation_overdue(const workout_t *w, uint32_t now_ms);
static void on_jump_unconfirmed(workout_t *w);
static void advance_jump(workout_t *w, uint32_t now_ms);
static void regulate(workout_t *w, uint32_t now_ms);
static void trace_when_due(workout_t *w, uint32_t now_ms);

void workout_init(workout_t *w, const workout_io_t *io, const hr_reg_params_t *params)
{
    memset(w, 0, sizeof(*w));
    w->io = *io;
    w->params = *params;
    w->state = WORKOUT_IDLE;
}

void workout_load_memory(workout_t *w, const hr_speed_memory_t *memory)
{
    w->memory = *memory;
}

bool workout_take_unsaved_memory(workout_t *w, hr_speed_memory_t *memory)
{
    if (!w->has_unsaved_memory) return false;

    *memory = w->memory;
    w->has_unsaved_memory = false;
    return true;
}

workout_start_result_t workout_start(workout_t *w, const workout_plan_t *plan,
                                     const workout_limits_t *limits, bool has_control,
                                     uint32_t now_ms)
{
    (void)now_ms;
    if (w->state != WORKOUT_IDLE) return WORKOUT_START_ACTIVE;
    if (!workout_plan_is_valid(plan, limits->hr_max_bpm)) return WORKOUT_START_INVALID;
    if (!has_control) return WORKOUT_START_NO_CONTROL;

    workout_io_t io = w->io;
    hr_reg_params_t params = w->params;
    hr_speed_memory_t memory = w->memory;
    bool has_unsaved_memory = w->has_unsaved_memory;
    workout_init(w, &io, &params);
    w->memory = memory;
    w->has_unsaved_memory = has_unsaved_memory;
    w->plan = *plan;
    w->limits = *limits;
    w->floor_kmh = limits->speed_min_kmh;
    const workout_step_t *first_step = &plan->steps[0];
    hr_reg_init(&w->regulator, &w->params, (uint8_t)first_step->hr_low, (uint8_t)first_step->hr_high);
    w->state = WORKOUT_ARMED;
    return WORKOUT_START_OK;
}

void workout_stop(workout_t *w)
{
    end_workout(w, WORKOUT_IDLE);
}

void workout_on_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    if (w->state == WORKOUT_IDLE || w->state == WORKOUT_STOPPED) return;

    note_elapsed(w, t, now_ms);
    w->telemetry_kmh = t->speed_kmh;
    w->last_hr_bpm = t->hr_bpm;
    if (w->state == WORKOUT_ARMED) {
        if (t->has_elapsed && t->elapsed_s > w->first_elapsed_s) enter_running(w, now_ms);
        return;
    }
    if (t->speed_kmh <= STOPPED_SPEED_KMH) {
        end_when_belt_stands_long(w, now_ms);
    } else {
        w->belt_standing = false;
        on_moving_belt_telemetry(w, t, now_ms);
    }
    note_interruption(w, now_ms);
}

static void note_elapsed(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    if (!t->has_elapsed) return;

    if (!w->has_previous_elapsed) {
        w->first_elapsed_s = t->elapsed_s;
    } else if (t->elapsed_s > w->previous_elapsed_s) {
        w->last_elapsed_rise_ms = now_ms;
    }
    w->has_previous_elapsed = true;
    w->previous_elapsed_s = t->elapsed_s;
}

static void enter_running(workout_t *w, uint32_t now_ms)
{
    w->state = WORKOUT_RUNNING;
    w->running_since_ms = now_ms;
    w->last_elapsed_rise_ms = now_ms;
    w->last_hr_packet_ms = now_ms;
    w->next_trace_ms = now_ms + TRACE_PERIOD_MS;
    begin_step_point(w);
    adopt_console_speed(w);
    notify_lifecycle(w, WORKOUT_LIFECYCLE_STARTED);
}

static void begin_step_point(workout_t *w)
{
    uint32_t end_ms = w->running_since_ms + workout_plan_step_end_s(&w->plan, w->step_index) * MS_PER_S;
    step_points_begin(&w->step_points, &w->plan.steps[w->step_index], end_ms);
}

// The regulator starts from the speed the console reports, so no command goes
static void adopt_console_speed(workout_t *w)
{
    set_target(w, w->telemetry_kmh);
    w->target_confirmed = true;
    hr_reg_resync(&w->regulator);
}

static void notify_lifecycle(workout_t *w, workout_lifecycle_t event)
{
    if (w->io.lifecycle != NULL) w->io.lifecycle(event, w->io.ctx);
}

// Leaving finished for idle is not a second end: the workout ended at finished
static void end_workout(workout_t *w, workout_state_t state)
{
    bool ends_now = is_in_progress(w->state);
    cancel_jump(w);
    w->state = state;
    if (!ends_now) return;

    remember_step_points(w);
    notify_lifecycle(w, WORKOUT_LIFECYCLE_ENDED);
}

// Only now, so the jumps of one workout all saw the same memory
static void remember_step_points(workout_t *w)
{
    uint8_t count = step_points_count(&w->step_points);
    for (uint8_t index = 0; index < count; index++) {
        hr_speed_memory_put(&w->memory, step_points_at(&w->step_points, index));
    }
    if (count > 0) w->has_unsaved_memory = true;
}

static bool is_in_progress(workout_state_t state)
{
    return state == WORKOUT_RUNNING || state == WORKOUT_HR_LOST || state == WORKOUT_HR_HIGH;
}

// A console speed at or below the minimum is the user's choice and is never raised
static void command_min_speed(workout_t *w)
{
    if (is_above_min_speed(w)) command_speed(w, w->limits.speed_min_kmh, false);
}

static void command_safety_min_speed(workout_t *w)
{
    if (is_above_min_speed(w)) command_speed(w, w->limits.speed_min_kmh, true);
}

static bool is_above_min_speed(const workout_t *w)
{
    return w->telemetry_kmh > w->limits.speed_min_kmh;
}

static void command_speed(workout_t *w, float speed_kmh, bool safety)
{
    set_target(w, speed_kmh);
    w->io.set_speed(speed_kmh, safety, w->io.ctx);
}

// Until the treadmill confirms a new target, a different telemetry speed is its lag
static void set_target(workout_t *w, float speed_kmh)
{
    w->target_kmh = speed_kmh;
    w->has_target = true;
    w->target_confirmed = false;
}

// The stop counts from the first packet with speed 0, so missing packets never end the workout
static void end_when_belt_stands_long(workout_t *w, uint32_t now_ms)
{
    if (!w->belt_standing) {
        w->belt_standing = true;
        w->belt_standing_since_ms = now_ms;
        cancel_jump(w);
        return;
    }
    if (now_ms - w->belt_standing_since_ms < BELT_STOP_MS) return;

    end_workout(w, WORKOUT_IDLE);
    w->io.log('I', "Pas zatrzymany — koniec treningu", w->io.ctx);
}

static void on_moving_belt_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    bool below_min = t->speed_kmh < w->limits.speed_min_kmh;
    w->floor_kmh = below_min ? t->speed_kmh : w->limits.speed_min_kmh;
    step_points_add_speed(&w->step_points, t->speed_kmh, now_ms);
    watch_console_speed(w, t->speed_kmh);
    watch_hr(w, t, now_ms);

    bool at_min = t->speed_kmh <= w->limits.speed_min_kmh + CONFIRM_TOLERANCE_KMH;
    if (w->state == WORKOUT_HR_HIGH && !w->stop_timer_running && at_min) start_stop_timer(w, now_ms);
}

static void watch_console_speed(workout_t *w, float speed_kmh)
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
    cancel_jump(w);
    command_speed(w, w->limits.speed_max_kmh, true);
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

    float distance_kmh = fabsf(speed_kmh - w->target_kmh);
    if (!w->target_confirmed) {
        w->target_confirmed = distance_kmh <= CONFIRM_TOLERANCE_KMH;
        return;
    }
    if (distance_kmh > MANUAL_CHANGE_KMH) adopt_manual_change(w, speed_kmh);
}

static void adopt_manual_change(workout_t *w, float speed_kmh)
{
    cancel_jump(w);
    set_target(w, speed_kmh);
    hr_reg_resync(&w->regulator);

    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Ręczna zmiana prędkości: %.1f km/h", (double)speed_kmh);
    w->io.log('I', text, w->io.ctx);
}

// A standing elapsed time means a paused treadmill that repeats its last heart rate
static void watch_hr(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    if (t->hr_bpm == 0) return;

    w->last_hr_packet_ms = now_ms;
    if (now_ms - w->last_elapsed_rise_ms > HR_FRESH_MS) return;

    hr_reg_add_sample(&w->regulator, t->hr_bpm, now_ms);
    step_points_add_hr(&w->step_points, t->hr_bpm, now_ms);
    if (t->hr_bpm > w->limits.hr_max_bpm) {
        on_hr_above_max(w, now_ms);
    } else {
        on_hr_within_max(w, now_ms);
    }
}

// The command goes once, when the protection turns on: raising the speed on the
// console afterwards is the user's choice and fighting it would be dangerous
static void on_hr_above_max(workout_t *w, uint32_t now_ms)
{
    if (w->state == WORKOUT_HR_HIGH || w->stop_timer_running) return;

    cancel_jump(w);
    command_safety_min_speed(w);
    if (w->state == WORKOUT_FINISHED) {
        start_stop_timer(w, now_ms);
    } else {
        w->state = WORKOUT_HR_HIGH;
    }
}

static void on_hr_within_max(workout_t *w, uint32_t now_ms)
{
    w->stop_timer_running = false;
    if (w->state != WORKOUT_HR_LOST && w->state != WORKOUT_HR_HIGH) return;

    if (is_time_up(w, now_ms)) {
        finish(w);
    } else {
        w->state = WORKOUT_RUNNING;
        hr_reg_resync(&w->regulator);
    }
}

static void start_stop_timer(workout_t *w, uint32_t now_ms)
{
    w->stop_timer_running = true;
    w->stop_timer_since_ms = now_ms;
}

void workout_on_disconnect(workout_t *w)
{
    if (w->state == WORKOUT_IDLE || w->state == WORKOUT_STOPPED) return;

    if (w->state == WORKOUT_ARMED) {
        w->io.log('I', "Utracono bieżnię przed startem treningu", w->io.ctx);
    } else {
        w->io.log('E', "Utracono bieżnię w trakcie treningu — pas może dalej jechać", w->io.ctx);
    }
    end_workout(w, WORKOUT_IDLE);
}

void workout_tick(workout_t *w, uint32_t now_ms)
{
    if (w->state == WORKOUT_IDLE || w->state == WORKOUT_ARMED || w->state == WORKOUT_STOPPED) return;

    // The tick enters hr_lost only after the step change, too late for the ended step
    if (is_hr_lost(w, now_ms)) step_points_interrupt(&w->step_points, now_ms);
    note_interruption(w, now_ms);
    if (is_in_progress(w->state)) advance_step(w, now_ms);
    trace_when_due(w, now_ms);
    if (is_hr_lost(w, now_ms)) on_hr_lost(w);
    bool counts_down = w->state == WORKOUT_RUNNING || w->state == WORKOUT_HR_LOST;
    if (counts_down && is_time_up(w, now_ms)) {
        finish(w);
        return;
    }
    if (w->stop_timer_running && now_ms - w->stop_timer_since_ms >= HR_HIGH_STOP_MS) {
        stop_belt(w, now_ms);
        return;
    }
    if (w->state == WORKOUT_RUNNING && is_belt_moving(w)) drive_speed(w, now_ms);
}

static void note_interruption(workout_t *w, uint32_t now_ms)
{
    if (w->state != WORKOUT_RUNNING || !is_belt_moving(w)) step_points_interrupt(&w->step_points, now_ms);
}

static bool is_belt_moving(const workout_t *w)
{
    return w->telemetry_kmh > STOPPED_SPEED_KMH;
}

// A late tick may pass several boundaries at once; the last step stays until the workout ends
static void advance_step(workout_t *w, uint32_t now_ms)
{
    uint8_t previous_index = w->step_index;
    while (w->step_index + 1 < w->plan.step_count && is_step_over(w, now_ms)) {
        w->step_index++;
    }
    if (w->step_index == previous_index) return;

    step_points_end(&w->step_points);
    begin_step_point(w);
    const workout_step_t *step = &w->plan.steps[w->step_index];
    hr_reg_set_range(&w->regulator, (uint8_t)step->hr_low, (uint8_t)step->hr_high);
    cancel_jump(w);
    if (!has_same_range(step, &w->plan.steps[previous_index])) start_jump(w, now_ms);
}

static bool is_step_over(const workout_t *w, uint32_t now_ms)
{
    return workout_running_ms(w, now_ms) >= workout_plan_step_end_s(&w->plan, w->step_index) * MS_PER_S;
}

static bool has_same_range(const workout_step_t *step, const workout_step_t *other)
{
    return step->hr_low == other->hr_low && step->hr_high == other->hr_high;
}

// Without a jump the regulator alone leads the speed into the new range
static void start_jump(workout_t *w, uint32_t now_ms)
{
    if (w->state != WORKOUT_RUNNING || !is_belt_moving(w) || w->over_max_latched) return;
    float average_bpm;
    if (!hr_reg_average_bpm(&w->regulator, now_ms, &average_bpm)) return;

    const workout_step_t *step = &w->plan.steps[w->step_index];
    speed_point_t current = { .hr_bpm = average_bpm, .speed_kmh = w->telemetry_kmh };
    jump_reference_t reference = jump_reference(w, current);
    speed_jump_start_t start = {
        .current = current,
        .reference = reference.point,
        .center_bpm = step_center_bpm(step),
        .speed_min_kmh = w->limits.speed_min_kmh,
        .speed_max_kmh = w->limits.speed_max_kmh,
        .allows_boost = w->plan.jump == WORKOUT_JUMP_BOOST,
    };
    speed_jump_start(&w->jump, &start, now_ms);
    log_jump(w, reference.source);
    command_jump_speed(w, now_ms);
}

static float step_center_bpm(const workout_step_t *step)
{
    return ((float)step->hr_low + (float)step->hr_high) / 2.0f;
}

static jump_reference_t jump_reference(const workout_t *w, speed_point_t current)
{
    const workout_step_t *step = &w->plan.steps[w->step_index];
    speed_point_t repeated;
    if (step_points_find(&w->step_points, step, &repeated)) {
        return (jump_reference_t){ .point = repeated, .source = "poprzednie powtórzenie" };
    }
    speed_point_t remembered;
    if (hr_speed_memory_find(&w->memory, step_center_bpm(step), &remembered)) {
        return (jump_reference_t){ .point = remembered, .source = "pamięć" };
    }
    return (jump_reference_t){ .point = current, .source = "oszacowanie" };
}

static void log_jump(workout_t *w, const char *source)
{
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Krok %u: skok do %.1f km/h, źródło: %s", (unsigned)(w->step_index + 1),
             (double)speed_jump_target_kmh(&w->jump), source);
    w->io.log('I', text, w->io.ctx);
}

// An unconfirmed target means the belt is still changing speed, so a telemetry
// that happens to match says nothing and the command goes
static void command_jump_speed(workout_t *w, uint32_t now_ms)
{
    float speed_kmh = speed_jump_speed_kmh(&w->jump);
    bool at_speed = fabsf(speed_kmh - w->telemetry_kmh) < HR_REG_MIN_CHANGE_KMH;
    if (!at_speed || !w->target_confirmed) {
        command_speed(w, speed_kmh, false);
        w->jump_command_ms = now_ms;
        return;
    }
    set_target(w, speed_kmh);
    w->target_confirmed = true;
}

// The regulator restarts from the telemetry speed, without its corrections from before the jump
static void cancel_jump(workout_t *w)
{
    if (speed_jump_phase(&w->jump) == SPEED_JUMP_OFF) return;

    speed_jump_cancel(&w->jump);
    hr_reg_resync(&w->regulator);
}

// Missing packets and a standing elapsed time both count as no fresh heart rate
static bool is_hr_lost(const workout_t *w, uint32_t now_ms)
{
    return now_ms - w->last_hr_packet_ms >= HR_LOST_MS ||
           now_ms - w->last_elapsed_rise_ms >= HR_LOST_MS;
}

// Without a heart rate nothing says it is still above the maximum, so the Stop is called off
static void on_hr_lost(workout_t *w)
{
    w->stop_timer_running = false;
    if (w->state != WORKOUT_RUNNING && w->state != WORKOUT_HR_HIGH) return;

    w->state = WORKOUT_HR_LOST;
    cancel_jump(w);
    command_safety_min_speed(w);
}

static bool is_time_up(const workout_t *w, uint32_t now_ms)
{
    return workout_running_ms(w, now_ms) >= workout_plan_duration_s(&w->plan) * MS_PER_S;
}

// The queue drops a normal speed while the safety command of hr_lost or hr_high
// is unconfirmed, so the minimum speed must go as safety
static void finish(workout_t *w)
{
    bool slowed_for_safety = w->state == WORKOUT_HR_LOST || w->state == WORKOUT_HR_HIGH;
    step_points_end(&w->step_points);
    end_workout(w, WORKOUT_FINISHED);
    if (slowed_for_safety) {
        command_safety_min_speed(w);
    } else {
        command_min_speed(w);
    }
}

static void stop_belt(workout_t *w, uint32_t now_ms)
{
    w->stopped_remaining_s = workout_remaining_s(w, now_ms);
    end_workout(w, WORKOUT_STOPPED);
    w->io.stop(w->io.ctx);
}

// The tick that ends the jump already regulates. The deadline goes first, so an
// overdue jump sends no further command
static void drive_speed(workout_t *w, uint32_t now_ms)
{
    if (is_jump_confirmation_overdue(w, now_ms)) on_jump_unconfirmed(w);
    if (speed_jump_phase(&w->jump) != SPEED_JUMP_OFF) {
        advance_jump(w, now_ms);
        if (speed_jump_phase(&w->jump) != SPEED_JUMP_OFF) return;
        hr_reg_resync(&w->regulator);
    }
    regulate(w, now_ms);
}

static bool is_jump_confirmation_overdue(const workout_t *w, uint32_t now_ms)
{
    if (speed_jump_phase(&w->jump) == SPEED_JUMP_OFF || w->target_confirmed) return false;

    return now_ms - w->jump_command_ms >= JUMP_CONFIRM_MS;
}

// The regulator takes over from the speed the belt really has
static void on_jump_unconfirmed(workout_t *w)
{
    speed_jump_cancel(&w->jump);
    adopt_console_speed(w);
    w->io.log('W', "Brak potwierdzenia skoku prędkości w 30 s", w->io.ctx);
}

static void advance_jump(workout_t *w, uint32_t now_ms)
{
    speed_jump_cycle_t cycle = { .now_ms = now_ms };
    cycle.has_average = hr_reg_average_bpm(&w->regulator, now_ms, &cycle.average_bpm);
    if (speed_jump_advance(&w->jump, &cycle)) command_jump_speed(w, now_ms);
}

// Above the maximum the queue drops a normal speed while the safety command of
// clamp_console_speed is unconfirmed
static void regulate(workout_t *w, uint32_t now_ms)
{
    if (w->over_max_latched) return;

    hr_reg_input_t input = {
        .now_ms = now_ms,
        .current_kmh = w->telemetry_kmh,
        .floor_kmh = w->floor_kmh,
        .max_kmh = w->limits.speed_max_kmh,
    };
    float target_kmh;
    if (!hr_reg_step(&w->regulator, &input, &target_kmh)) return;

    command_speed(w, target_kmh, false);
}

// Signed difference keeps the comparison right when the ms counter wraps
static void trace_when_due(workout_t *w, uint32_t now_ms)
{
    if ((int32_t)(now_ms - w->next_trace_ms) < 0) return;

    w->next_trace_ms += TRACE_PERIOD_MS;
    if (w->io.trace == NULL) return;

    workout_trace_row_t row = workout_trace_row(w, now_ms);
    w->io.trace(&row, w->io.ctx);
}

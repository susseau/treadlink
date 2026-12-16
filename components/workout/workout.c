#include "workout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MIN_DURATION_S 60
#define MAX_DURATION_S 7200
#define MS_PER_S 1000
#define HR_FRESH_MS 5000
#define HR_LOST_MS 15000
#define HR_HIGH_STOP_MS 60000
#define BELT_STOP_MS 10000
#define STOPPED_SPEED_KMH 0.05f
#define CONFIRM_TOLERANCE_KMH 0.15f
#define MANUAL_CHANGE_KMH 0.3f
// Margin for the echo of the limit in mph mode, e.g. 6.84 mph = 11.008 km/h
#define MAX_SPEED_ECHO_KMH 0.05f
#define LOG_TEXT_SIZE 96
#define TRACE_PERIOD_MS 5000
#define TRACE_01BPM_PER_BPM 10.0f
#define TRACE_001KMH_PER_KMH 100.0f
#define TRACE_0001KMH_PER_KMH 1000.0f

static bool is_plan_valid(const workout_plan_t *plan, const workout_limits_t *limits);
static void note_elapsed(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void enter_running(workout_t *w, uint32_t now_ms);
static void adopt_console_speed(workout_t *w);
static void notify_lifecycle(workout_t *w, workout_lifecycle_t event);
static void end_workout(workout_t *w, workout_state_t state);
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
static bool is_hr_lost(const workout_t *w, uint32_t now_ms);
static void on_hr_lost(workout_t *w);
static bool is_time_up(const workout_t *w, uint32_t now_ms);
static void finish(workout_t *w);
static void stop_belt(workout_t *w, uint32_t now_ms);
static void regulate(workout_t *w, uint32_t now_ms);
static uint32_t remaining_s(const workout_t *w, uint32_t now_ms);
static uint32_t running_ms(const workout_t *w, uint32_t now_ms);
static void trace_when_due(workout_t *w, uint32_t now_ms);
static workout_trace_row_t build_trace_row(const workout_t *w, uint32_t now_ms);
static void add_trace_hr_average(const workout_t *w, uint32_t now_ms, workout_trace_row_t *row);
static void add_trace_increments(const workout_t *w, workout_trace_row_t *row);

void workout_init(workout_t *w, const workout_io_t *io, const hr_reg_params_t *params)
{
    memset(w, 0, sizeof(*w));
    w->io = *io;
    w->params = *params;
    w->state = WORKOUT_IDLE;
}

workout_start_result_t workout_start(workout_t *w, const workout_plan_t *plan,
                                     const workout_limits_t *limits, bool has_control,
                                     uint32_t now_ms)
{
    (void)now_ms;
    if (w->state != WORKOUT_IDLE) return WORKOUT_START_ACTIVE;
    if (!is_plan_valid(plan, limits)) return WORKOUT_START_INVALID;
    if (!has_control) return WORKOUT_START_NO_CONTROL;

    workout_io_t io = w->io;
    hr_reg_params_t params = w->params;
    workout_init(w, &io, &params);
    w->plan = *plan;
    w->limits = *limits;
    w->floor_kmh = limits->speed_min_kmh;
    hr_reg_init(&w->regulator, &w->params, plan->hr_low, plan->hr_high);
    w->state = WORKOUT_ARMED;
    return WORKOUT_START_OK;
}

static bool is_plan_valid(const workout_plan_t *plan, const workout_limits_t *limits)
{
    return plan->hr_low < plan->hr_high && plan->hr_high <= limits->hr_max_bpm &&
           plan->duration_s >= MIN_DURATION_S && plan->duration_s <= MAX_DURATION_S;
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
        return;
    }
    w->belt_standing = false;
    on_moving_belt_telemetry(w, t, now_ms);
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
    adopt_console_speed(w);
    notify_lifecycle(w, WORKOUT_LIFECYCLE_STARTED);
}

// The regulator starts from the speed the user set on the console, so no command goes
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
    w->state = state;
    if (ends_now) notify_lifecycle(w, WORKOUT_LIFECYCLE_ENDED);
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
    if (w->state == WORKOUT_RUNNING && w->telemetry_kmh > STOPPED_SPEED_KMH) regulate(w, now_ms);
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
    command_safety_min_speed(w);
}

static bool is_time_up(const workout_t *w, uint32_t now_ms)
{
    return running_ms(w, now_ms) >= w->plan.duration_s * MS_PER_S;
}

// A normal command would replace the safety command of hr_lost or hr_high still
// waiting in the queue and end its retries
static void finish(workout_t *w)
{
    bool slowed_for_safety = w->state == WORKOUT_HR_LOST || w->state == WORKOUT_HR_HIGH;
    end_workout(w, WORKOUT_FINISHED);
    if (slowed_for_safety) {
        command_safety_min_speed(w);
    } else {
        command_min_speed(w);
    }
}

static void stop_belt(workout_t *w, uint32_t now_ms)
{
    w->stopped_remaining_s = remaining_s(w, now_ms);
    end_workout(w, WORKOUT_STOPPED);
    w->io.stop(w->io.ctx);
}

// Above the maximum a normal command would replace the safety command of
// clamp_console_speed still waiting in the queue and end its retries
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

static uint32_t remaining_s(const workout_t *w, uint32_t now_ms)
{
    if (w->state == WORKOUT_ARMED) return w->plan.duration_s;
    if (w->state == WORKOUT_STOPPED) return w->stopped_remaining_s;
    if (w->state == WORKOUT_FINISHED) return 0;

    uint32_t running_s = running_ms(w, now_ms) / MS_PER_S;
    return running_s < w->plan.duration_s ? w->plan.duration_s - running_s : 0;
}

static uint32_t running_ms(const workout_t *w, uint32_t now_ms)
{
    return now_ms - w->running_since_ms;
}

// Signed difference keeps the comparison right when the ms counter wraps
static void trace_when_due(workout_t *w, uint32_t now_ms)
{
    if ((int32_t)(now_ms - w->next_trace_ms) < 0) return;

    w->next_trace_ms += TRACE_PERIOD_MS;
    if (w->io.trace == NULL) return;

    workout_trace_row_t row = build_trace_row(w, now_ms);
    w->io.trace(&row, w->io.ctx);
}

// The target is the workout's, so it also holds a console speed adopted without a command
static workout_trace_row_t build_trace_row(const workout_t *w, uint32_t now_ms)
{
    workout_trace_row_t row = {
        .t_s = (uint16_t)(running_ms(w, now_ms) / MS_PER_S),
        .state = workout_state_name(w->state),
        .hr_bpm = w->last_hr_bpm,
        .hr_low = w->plan.hr_low,
        .hr_high = w->plan.hr_high,
        .speed_001kmh = (uint16_t)lroundf(w->telemetry_kmh * TRACE_001KMH_PER_KMH),
        .has_target = w->has_target,
        .target_001kmh = (uint16_t)lroundf(w->target_kmh * TRACE_001KMH_PER_KMH),
    };
    add_trace_hr_average(w, now_ms, &row);
    add_trace_increments(w, &row);
    return row;
}

static void add_trace_hr_average(const workout_t *w, uint32_t now_ms, workout_trace_row_t *row)
{
    float average_bpm;
    row->has_hr_avg = hr_reg_average_bpm(&w->regulator, now_ms, &average_bpm);
    if (row->has_hr_avg) row->hr_avg_01bpm = (uint16_t)lroundf(average_bpm * TRACE_01BPM_PER_BPM);
}

// Outside running the regulator does not compute, so its last increments would mislead
static void add_trace_increments(const workout_t *w, workout_trace_row_t *row)
{
    if (w->state != WORKOUT_RUNNING) return;

    hr_reg_cycle_t cycle = hr_reg_last_cycle(&w->regulator);
    row->has_increments = true;
    row->dv_p_0001kmh = (int16_t)lroundf(cycle.dv_p_kmh * TRACE_0001KMH_PER_KMH);
    row->dv_i_0001kmh = (int16_t)lroundf(cycle.dv_i_kmh * TRACE_0001KMH_PER_KMH);
}

workout_status_t workout_get_status(const workout_t *w, uint32_t now_ms)
{
    workout_status_t status = { .state = w->state };
    if (w->state == WORKOUT_IDLE) return status;

    status.hr_low = w->plan.hr_low;
    status.hr_high = w->plan.hr_high;
    status.target_kmh = w->target_kmh;
    status.has_target = w->has_target;
    status.remaining_s = remaining_s(w, now_ms);
    return status;
}

const char *workout_state_name(workout_state_t state)
{
    switch (state) {
    case WORKOUT_IDLE: return "idle";
    case WORKOUT_ARMED: return "armed";
    case WORKOUT_RUNNING: return "running";
    case WORKOUT_HR_LOST: return "hr_lost";
    case WORKOUT_HR_HIGH: return "hr_high";
    case WORKOUT_STOPPED: return "stopped";
    case WORKOUT_FINISHED: return "finished";
    }
    return "idle";
}

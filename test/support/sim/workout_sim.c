#include "workout_sim.h"
#include <string.h>
#include "hr_regulator.h"

#define SIM_STEP_MS 1000

static void command_runner(float speed_kmh, void *ctx);
static bool is_average_in_range(const workout_sim_t *sim);
static void ignore_stop(void *ctx);
static void ignore_log(char level, const char *text, void *ctx);
static uint32_t now_ms(const workout_sim_t *sim);

void workout_sim_init(workout_sim_t *sim, const workout_sim_runner_t *runner)
{
    memset(sim, 0, sizeof(*sim));
    runner_sim_init(&sim->runner, &runner->params, runner->speed_kmh, runner->hr_bpm);
    workout_io_t io = {
        .regulate_speed = command_runner, .protect_speed = command_runner,
        .stop = ignore_stop, .log = ignore_log, .ctx = sim,
    };
    workout_init(&sim->workout, &io, &HR_REG_DEFAULT_PARAMS);
}

workout_start_result_t workout_sim_start(workout_sim_t *sim, const workout_plan_t *plan,
                                         const workout_limits_t *limits)
{
    return workout_start(&sim->workout, plan, limits, true, 0);
}

void workout_sim_measure(workout_sim_t *sim, run_metrics_t *metrics)
{
    sim->metrics = metrics;
}

// The reading of this second precedes the workout cycle, so it still belongs to the ending step
workout_status_t workout_sim_run_second(workout_sim_t *sim)
{
    sim->now_s++;
    runner_sim_advance(&sim->runner, now_ms(sim));
    uint8_t hr_bpm = runner_sim_hr_bpm(&sim->runner);
    float speed_kmh = runner_sim_speed_kmh(&sim->runner);
    run_metrics_note_second(sim->metrics, (run_metrics_second_t){ sim->now_s, hr_bpm, speed_kmh });

    workout_telemetry_t telemetry = {
        .speed_kmh = speed_kmh, .hr_bpm = hr_bpm, .elapsed_s = (uint16_t)sim->now_s, .has_elapsed = true,
    };
    workout_on_telemetry(&sim->workout, &telemetry, now_ms(sim));
    workout_tick(&sim->workout, now_ms(sim));
    return workout_get_status(&sim->workout, now_ms(sim));
}

static void command_runner(float speed_kmh, void *ctx)
{
    workout_sim_t *sim = ctx;
    run_metrics_note_command(sim->metrics, (run_metrics_command_t){
        .now_s = sim->now_s,
        .from_kmh = runner_sim_speed_kmh(&sim->runner),
        .to_kmh = speed_kmh,
        .avg_in_range = is_average_in_range(sim),
    });
    runner_sim_command(&sim->runner, speed_kmh, now_ms(sim));
}

// workout.regulator is private to the component; read here because the measures need
// the same average the regulator picks its step limit with
static bool is_average_in_range(const workout_sim_t *sim)
{
    float average_bpm;
    if (!hr_reg_average_bpm(&sim->workout.regulator, now_ms(sim), &average_bpm)) {
        return false;
    }
    return average_bpm >= (float)sim->metrics->hr_low && average_bpm <= (float)sim->metrics->hr_high;
}

static void ignore_stop(void *ctx)
{
    (void)ctx;
}

static void ignore_log(char level, const char *text, void *ctx)
{
    (void)level;
    (void)text;
    (void)ctx;
}

static uint32_t now_ms(const workout_sim_t *sim)
{
    return sim->now_s * SIM_STEP_MS;
}

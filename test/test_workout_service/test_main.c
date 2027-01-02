// Workout through the service: which treadmill command is left waiting after a stop, the distance and
// the copy of the plan with its usual speeds and speed limits.
// setUp resets the fakes and starts the service anew, nothing else to clean up.
// Run: pio test -e native -f test_workout_service
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "cmd_queue.h"
#include "event_log.h"
#include "ftms_cp.h"
#include "ftms_parse.h"
#include "hr_regulator.h"
#include "hr_speed_memory.h"
#include "settings.h"
#include "treadmill_telemetry.h"
#include "workout.h"
#include "workout_trace.h"

// The service calls the ESP services, which the fakes below stand in for
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "../../components/workout_service/hr_speed_store.c"
#include "../../components/workout_service/workout_service.c"
#pragma GCC diagnostic pop

#define FLOAT_TOLERANCE 0.001f
#define LOG_TEXT_SIZE 128

static const workout_plan_t TEN_MINUTE_PLAN = {
    .steps = { { .hr_low = 117, .hr_high = 137, .duration_s = 600 } }, .step_count = 1,
};
static const workout_plan_t ONE_MINUTE_PLAN = {
    .steps = { { .hr_low = 117, .hr_high = 137, .duration_s = 60 } }, .step_count = 1,
};

// --- FreeRTOS and system fakes ---

static bool s_mutex_held;
static TaskFunction_t s_tick_task;
static jmp_buf s_tick_pass_done;
static int s_delays_in_pass;

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    s_mutex_held = false;
    return (SemaphoreHandle_t)&s_mutex_held;
}

// One thread, so taking a held mutex would be a deadlock on the device
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks)
{
    (void)mutex;
    (void)ticks;
    TEST_ASSERT_FALSE_MESSAGE(s_mutex_held, "mutex taken while held");
    s_mutex_held = true;
    return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex)
{
    (void)mutex;
    s_mutex_held = false;
    return pdTRUE;
}

BaseType_t xTaskCreate(TaskFunction_t task, const char *name, uint32_t stack_depth, void *arg,
                       UBaseType_t priority, TaskHandle_t *created_task)
{
    (void)name;
    (void)stack_depth;
    (void)arg;
    (void)priority;
    (void)created_task;
    s_tick_task = task;
    return pdPASS;
}

// The task loop waits here: the first wait of a pass returns, the second ends the pass
void vTaskDelay(TickType_t ticks)
{
    (void)ticks;
    if (s_delays_in_pass++ > 0) longjmp(s_tick_pass_done, 1);
}

static void run_tick(void)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(s_tick_task, "tick task not created");
    s_delays_in_pass = 0;
    if (setjmp(s_tick_pass_done) == 0) s_tick_task(NULL);
}

UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task)
{
    (void)task;
    return 1024;
}

uint32_t esp_get_free_heap_size(void)
{
    return 100 * 1024;
}

uint32_t esp_get_minimum_free_heap_size(void)
{
    return 80 * 1024;
}

// Any value but 0, which the service rejects as a workout id
void esp_fill_random(void *buf, size_t len)
{
    memset(buf, 1, len);
}

const char *esp_err_to_name(esp_err_t code)
{
    return code == ESP_ERR_INVALID_STATE ? "ESP_ERR_INVALID_STATE" : "UNEXPECTED";
}

// --- Settings, clock and event log fakes ---

static uint32_t s_now_ms;
static int s_error_count;
static char s_last_error[LOG_TEXT_SIZE];
// The only point of the stored speed memory; NULL = nothing stored
static const speed_point_t *s_stored_point;
static treadlink_config_t s_settings;

treadlink_config_t settings_get(void)
{
    return s_settings;
}

settings_io_status_t nvs_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len)
{
    (void)ctx;
    TEST_ASSERT_EQUAL_STRING("hr_speed", key);
    if (s_stored_point == NULL) return SETTINGS_IO_NOT_FOUND;
    TEST_ASSERT_TRUE(cap >= HR_SPEED_MEMORY_BLOB_SIZE);

    hr_speed_memory_t memory = { 0 };
    hr_speed_memory_put(&memory, *s_stored_point);
    hr_speed_memory_encode(&memory, buf);
    *len = HR_SPEED_MEMORY_BLOB_SIZE;
    return SETTINGS_IO_OK;
}

settings_io_status_t nvs_blob_set(void *ctx, const char *key, const void *buf, size_t len)
{
    (void)ctx;
    (void)key;
    (void)buf;
    (void)len;
    return SETTINGS_IO_OK;
}

uint32_t event_log_now_ms(void)
{
    return s_now_ms;
}

void event_log_text(char level, const char *text, void *ctx)
{
    (void)ctx;
    if (level != 'E') return;
    s_error_count++;
    snprintf(s_last_error, sizeof(s_last_error), "%s", text);
}

void event_log(char level, const char *fmt, ...)
{
    char text[LOG_TEXT_SIZE];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    event_log_text(level, text, NULL);
}

// --- Treadmill command fake: holds the one command that waits for the treadmill ---

static bool s_is_command_waiting;
static cmdq_command_t s_waiting_command;
static esp_err_t s_set_speed_result;

bool ftms_cmd_has_control(void)
{
    return true;
}

esp_err_t ftms_cmd_set_speed(float speed_kmh, cmdq_priority_t priority)
{
    if (s_set_speed_result != ESP_OK) return s_set_speed_result;
    s_is_command_waiting = true;
    s_waiting_command = (cmdq_command_t){ .kind = CMDQ_SET_SPEED, .priority = priority, .speed_kmh = speed_kmh };
    return ESP_OK;
}

esp_err_t ftms_cmd_stop(void)
{
    s_is_command_waiting = true;
    s_waiting_command = (cmdq_command_t){ .kind = CMDQ_STOP, .priority = CMDQ_SAFETY };
    return ESP_OK;
}

void ftms_cmd_cancel_pending(void)
{
    s_is_command_waiting = false;
}

// --- Tests ---

static uint16_t s_elapsed_s;

static void reset_service(void)
{
    s_now_ms = 1000;
    s_elapsed_s = 0;
    s_error_count = 0;
    s_last_error[0] = '\0';
    s_is_command_waiting = false;
    s_set_speed_result = ESP_OK;
    s_tick_task = NULL;
    s_settings = (treadlink_config_t){ .speed_max_kmh = 11.0f, .speed_min_kmh = 1.6f, .hr_max_bpm = 175 };
    // The service sets it only on a start; on the device a restart clears it
    s_workout_id = 0;
    TEST_ASSERT_EQUAL_INT(ESP_OK, workout_service_init());
}

void setUp(void)
{
    s_stored_point = NULL;
    reset_service();
}

void tearDown(void) {}

// One second of the treadmill's elapsed time: a packet with the sample, then the tick
static void pass_one_second_with(telemetry_sample_t sample, uint8_t hr_bpm)
{
    s_now_ms += 1000;
    s_elapsed_s++;
    const ftms_treadmill_data_t packet = {
        .hr_bpm = hr_bpm, .has_hr = hr_bpm > 0, .elapsed_s = s_elapsed_s, .has_elapsed = true,
    };
    workout_service_on_telemetry(&packet, &sample);
    run_tick();
}

static void pass_one_second(float speed_kmh, uint8_t hr_bpm)
{
    pass_one_second_with((telemetry_sample_t){ .speed_kmh = speed_kmh }, hr_bpm);
}

static void assert_state(workout_state_t state)
{
    TEST_ASSERT_EQUAL_INT(state, workout_service_get_status().state);
}

static void start_running(const workout_plan_t *plan, float speed_kmh)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_service_start(plan));
    pass_one_second(speed_kmh, 0);
    pass_one_second(speed_kmh, 0);
    assert_state(WORKOUT_RUNNING);
}

static void assert_waiting_speed(float speed_kmh, cmdq_priority_t priority)
{
    TEST_ASSERT_TRUE_MESSAGE(s_is_command_waiting, "no command waits");
    TEST_ASSERT_EQUAL_INT(CMDQ_SET_SPEED, s_waiting_command.kind);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_kmh, s_waiting_command.speed_kmh);
    TEST_ASSERT_EQUAL_INT(priority, s_waiting_command.priority);
}

static void assert_waiting_belt_stop(void)
{
    TEST_ASSERT_TRUE_MESSAGE(s_is_command_waiting, "no command waits");
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, s_waiting_command.kind);
}

static void test_stop_leaves_minimum_speed_waiting(void)
{
    start_running(&TEN_MINUTE_PLAN, 5.0f);

    workout_service_stop();

    assert_state(WORKOUT_IDLE);
    assert_waiting_speed(1.6f, CMDQ_SAFETY);
}

// A speed command could start a standing belt again
static void test_stop_with_standing_belt_sends_nothing(void)
{
    start_running(&TEN_MINUTE_PLAN, 5.0f);
    pass_one_second_with((telemetry_sample_t){ .speed_kmh = 5.0f, .belt_stopped = true }, 0);

    workout_service_stop();

    assert_state(WORKOUT_IDLE);
    TEST_ASSERT_FALSE(s_is_command_waiting);
}

static void test_status_has_distance_from_workout_start(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_service_start(&TEN_MINUTE_PLAN));
    pass_one_second_with((telemetry_sample_t){ .speed_kmh = 5.0f, .distance_m = 500 }, 0);
    pass_one_second_with((telemetry_sample_t){ .speed_kmh = 5.0f, .distance_m = 500 }, 0);
    assert_state(WORKOUT_RUNNING);

    pass_one_second_with((telemetry_sample_t){ .speed_kmh = 5.0f, .distance_m = 512 }, 0);

    TEST_ASSERT_EQUAL_UINT32(12, workout_service_get_status().distance_m);
}

static void test_stop_drops_earlier_command(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_service_start(&TEN_MINUTE_PLAN));
    assert_state(WORKOUT_ARMED);
    ftms_cmd_set_speed(8.0f, CMDQ_NORMAL);

    workout_service_stop();

    assert_state(WORKOUT_IDLE);
    TEST_ASSERT_FALSE(s_is_command_waiting);
}

static void test_second_stop_keeps_minimum_speed_waiting(void)
{
    start_running(&TEN_MINUTE_PLAN, 5.0f);

    workout_service_stop();
    workout_service_stop();

    assert_waiting_speed(1.6f, CMDQ_SAFETY);
}

static void test_stop_after_workout_end_keeps_waiting_command(void)
{
    start_running(&ONE_MINUTE_PLAN, 5.0f);
    for (int second = 0; second < 60; second++) {
        pass_one_second(5.0f, 125);
    }
    assert_state(WORKOUT_FINISHED);
    assert_waiting_speed(1.6f, CMDQ_NORMAL);

    workout_service_stop();

    assert_state(WORKOUT_IDLE);
    assert_waiting_speed(1.6f, CMDQ_NORMAL);

    reset_service();
    start_running(&TEN_MINUTE_PLAN, 1.6f);
    // Above hr_max 175 at the minimum speed: the belt is stopped after 60 s
    for (int second = 0; second < 62; second++) {
        pass_one_second(1.6f, 180);
    }
    assert_state(WORKOUT_STOPPED);
    assert_waiting_belt_stop();

    workout_service_stop();

    assert_state(WORKOUT_IDLE);
    assert_waiting_belt_stop();
}

static void test_stop_without_control_logs_refusal(void)
{
    start_running(&TEN_MINUTE_PLAN, 5.0f);
    s_set_speed_result = ESP_ERR_INVALID_STATE;

    workout_service_stop();

    assert_state(WORKOUT_IDLE);
    TEST_ASSERT_EQUAL_INT(1, s_error_count);
    TEST_ASSERT_EQUAL_STRING("Bieżnia nie dostała komendy prędkości: ESP_ERR_INVALID_STATE", s_last_error);
}

static void test_copy_plan_before_first_start_gives_nothing(void)
{
    workout_started_plan_t started;
    workout_started_plan_t untouched;
    memset(&started, 0x5a, sizeof(started));
    memset(&untouched, 0x5a, sizeof(untouched));

    TEST_ASSERT_EQUAL_UINT64(0, workout_service_copy_plan(&started));

    TEST_ASSERT_EQUAL_MEMORY(&untouched, &started, sizeof(started));
}

static void assert_copy_of_ten_minute_plan(const char *moment)
{
    workout_started_plan_t started = { 0 };

    uint64_t id = workout_service_copy_plan(&started);

    TEST_ASSERT_TRUE_MESSAGE(id != 0, moment);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(workout_service_workout_id(), id, moment);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, started.plan.step_count, moment);
    TEST_ASSERT_EQUAL_INT_MESSAGE(117, started.plan.steps[0].hr_low, moment);
    TEST_ASSERT_EQUAL_INT_MESSAGE(137, started.plan.steps[0].hr_high, moment);
    TEST_ASSERT_EQUAL_INT_MESSAGE(600, started.plan.steps[0].duration_s, moment);
}

static void test_copy_plan_gives_last_started_plan(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_service_start(&TEN_MINUTE_PLAN));
    assert_copy_of_ten_minute_plan("after the start");

    workout_service_stop();

    assert_copy_of_ten_minute_plan("after the stop");
}

static void assert_copied_usual_speed(float expected_kmh, const char *moment)
{
    workout_started_plan_t started = { 0 };

    workout_service_copy_plan(&started);

    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(FLOAT_TOLERANCE, expected_kmh, started.usual_speeds_kmh[0], moment);
}

// The point is in the middle of the 117-137 range, so its speed is the usual one
static void test_copy_plan_gives_usual_speed_from_stored_memory(void)
{
    static const speed_point_t stored_point = { .hr_bpm = 127.0f, .speed_kmh = 8.0f };
    s_stored_point = &stored_point;
    reset_service();

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_service_start(&TEN_MINUTE_PLAN));
    assert_copied_usual_speed(8.0f, "after the start");

    workout_service_stop();

    assert_copied_usual_speed(8.0f, "after the stop");
}

static void assert_copied_limits_from_start(const char *moment)
{
    workout_started_plan_t started = { 0 };

    workout_service_copy_plan(&started);

    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(FLOAT_TOLERANCE, 1.6f, started.limits.speed_min_kmh, moment);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(FLOAT_TOLERANCE, 11.0f, started.limits.speed_max_kmh, moment);
}

static void test_copy_plan_keeps_limits_from_start(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_service_start(&TEN_MINUTE_PLAN));

    s_settings.speed_min_kmh = 2.0f;
    s_settings.speed_max_kmh = 9.0f;
    assert_copied_limits_from_start("after the change of the settings");

    workout_service_stop();

    assert_copied_limits_from_start("after the stop");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_stop_leaves_minimum_speed_waiting);
    RUN_TEST(test_stop_with_standing_belt_sends_nothing);
    RUN_TEST(test_status_has_distance_from_workout_start);
    RUN_TEST(test_stop_drops_earlier_command);
    RUN_TEST(test_second_stop_keeps_minimum_speed_waiting);
    RUN_TEST(test_stop_after_workout_end_keeps_waiting_command);
    RUN_TEST(test_stop_without_control_logs_refusal);
    RUN_TEST(test_copy_plan_before_first_start_gives_nothing);
    RUN_TEST(test_copy_plan_gives_last_started_plan);
    RUN_TEST(test_copy_plan_gives_usual_speed_from_stored_memory);
    RUN_TEST(test_copy_plan_keeps_limits_from_start);
    return UNITY_END();
}

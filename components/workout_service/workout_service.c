#include "workout_service.h"
#include "ble_ftms_client.h"
#include "config_store.h"
#include "ftms_cmd.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define TICK_PERIOD_MS 1000
#define TICK_TASK_STACK 4096
#define TICK_TASK_PRIORITY 5

static SemaphoreHandle_t s_mutex;
static workout_t s_workout;
static workout_trace_t s_trace;
static void (*s_web_log_fn)(char level, const char *fmt, ...);

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void log_to_web(char level, const char *text, void *ctx)
{
    if (s_web_log_fn) {
        s_web_log_fn(level, "%s", text);
    }
}

// A refused command (no treadmill control) must not vanish silently, above all a safety one
static void log_refused(esp_err_t err, bool safety, const char *what)
{
    if (err == ESP_OK || s_web_log_fn == NULL) return;
    s_web_log_fn(safety ? 'E' : 'W', "Bieżnia nie dostała komendy %s: %s",
                 what, esp_err_to_name(err));
}

static void send_speed(float speed_kmh, bool safety, void *ctx)
{
    log_refused(ftms_cmd_set_speed(speed_kmh, safety ? CMDQ_SAFETY : CMDQ_NORMAL),
                safety, "prędkości");
}

static void send_stop(void *ctx)
{
    log_refused(ftms_cmd_stop(), true, "Stop");
}

// The workout calls it from tick and telemetry, so already under s_mutex
static void record_trace_row(const workout_trace_row_t *row, void *ctx)
{
    workout_trace_append(&s_trace, row);
}

// The heap during a workout was never measured: both ends of it go to the log
static void log_free_heap(workout_lifecycle_t event, void *ctx)
{
    if (s_web_log_fn == NULL) return;
    s_web_log_fn('I', "Wolna pamięć: %lu KB (min %lu KB)",
                 (unsigned long)(esp_get_free_heap_size() / 1024),
                 (unsigned long)(esp_get_minimum_free_heap_size() / 1024));
}

static void tick_task(void *arg)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(TICK_PERIOD_MS));
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        workout_tick(&s_workout, now_ms());
        xSemaphoreGive(s_mutex);
    }
}

esp_err_t workout_service_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const workout_io_t io = {
        .set_speed = send_speed, .stop = send_stop, .log = log_to_web,
        .trace = record_trace_row, .lifecycle = log_free_heap, .ctx = NULL,
    };
    workout_init(&s_workout, &io, &HR_REG_DEFAULT_PARAMS);

    if (xTaskCreate(tick_task, "workout", TICK_TASK_STACK, NULL, TICK_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void workout_service_set_log_cb(void (*fn)(char, const char *, ...))
{
    s_web_log_fn = fn;
}

workout_start_result_t workout_service_start(const workout_plan_t *plan)
{
    treadlink_config_t config;
    config_store_load(&config);
    const workout_limits_t limits = {
        .speed_max_kmh = config.speed_max_kmh,
        .speed_min_kmh = config.speed_min_kmh,
        .hr_max_bpm = config.hr_max_bpm,
    };
    bool has_control = ftms_client_has_control();

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    workout_start_result_t result = workout_start(&s_workout, plan, &limits, has_control, now_ms());
    if (result == WORKOUT_START_OK) {
        workout_trace_clear(&s_trace);
    }
    xSemaphoreGive(s_mutex);
    return result;
}

void workout_service_stop(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    workout_stop(&s_workout);
    // Inside the lock, so no tick or telemetry queues a command between the two calls
    ftms_cmd_cancel_pending();
    xSemaphoreGive(s_mutex);
}

void workout_service_on_telemetry(const ftms_treadmill_data_t *ftms, float speed_kmh)
{
    const workout_telemetry_t telemetry = {
        .speed_kmh = speed_kmh,
        .hr_bpm = ftms->has_hr ? ftms->hr_bpm : 0,
        .elapsed_s = ftms->elapsed_s,
        .has_elapsed = ftms->has_elapsed,
    };
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    workout_on_telemetry(&s_workout, &telemetry, now_ms());
    xSemaphoreGive(s_mutex);
}

void workout_service_on_disconnect(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    workout_on_disconnect(&s_workout);
    xSemaphoreGive(s_mutex);
}

workout_status_t workout_service_get_status(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    workout_status_t status = workout_get_status(&s_workout, now_ms());
    xSemaphoreGive(s_mutex);
    return status;
}

bool workout_service_is_idle(void)
{
    return workout_service_get_status().state == WORKOUT_IDLE;
}

uint16_t workout_service_trace_rows(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint16_t rows = workout_trace_count(&s_trace);
    xSemaphoreGive(s_mutex);
    return rows;
}

uint16_t workout_service_copy_trace(uint16_t first, workout_trace_row_t *out, uint16_t max_rows)
{
    const workout_trace_slice_t slice = {.first = first, .max_rows = max_rows};
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint16_t copied = workout_trace_copy(&s_trace, slice, out);
    xSemaphoreGive(s_mutex);
    return copied;
}

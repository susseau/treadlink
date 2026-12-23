#include "workout_service.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "settings.h"
#include "event_log.h"
#include "hr_speed_store.h"
#include "nvs_blob.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define TICK_PERIOD_MS 1000
// The tick task also writes the speed memory to NVS
#define TICK_TASK_STACK 6144
#define TICK_TASK_PRIORITY 5

static SemaphoreHandle_t s_mutex;
static workout_t s_workout;
static workout_trace_t s_trace;

static const hr_speed_store_t HR_SPEED_STORE = {
    .io = { .blob_get = nvs_blob_get, .blob_set = nvs_blob_set, .ctx = NULL },
    .log = event_log_text,
};

// A refused command (no treadmill control) must not vanish silently, above all a safety one
static void log_refused(esp_err_t err, bool safety, const char *what)
{
    if (err == ESP_OK) return;
    event_log(safety ? 'E' : 'W', "Bieżnia nie dostała komendy %s: %s",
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
    event_log('I', "Wolna pamięć: %lu KB (min %lu KB)",
              (unsigned long)(esp_get_free_heap_size() / 1024),
              (unsigned long)(esp_get_minimum_free_heap_size() / 1024));
}

// The NVS write was never measured on this stack: every attempt logs what is left
static void save_memory(const hr_speed_memory_t *memory)
{
    hr_speed_store_save(&HR_SPEED_STORE, memory);
    event_log('I', "Zapas stosu wątku treningu: %u B", (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

// The flash write takes long, so it runs on a copy, after the lock is released
static void tick_task(void *arg)
{
    hr_speed_memory_t memory;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(TICK_PERIOD_MS));
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        workout_tick(&s_workout, event_log_now_ms());
        bool has_unsaved_memory = workout_take_unsaved_memory(&s_workout, &memory);
        xSemaphoreGive(s_mutex);
        if (has_unsaved_memory) save_memory(&memory);
    }
}

esp_err_t workout_service_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const workout_io_t io = {
        .set_speed = send_speed, .stop = send_stop, .log = event_log_text,
        .trace = record_trace_row, .lifecycle = log_free_heap, .ctx = NULL,
    };
    workout_init(&s_workout, &io, &HR_REG_DEFAULT_PARAMS);
    // Before the task exists, so nothing else touches the workout yet
    hr_speed_memory_t memory;
    hr_speed_store_load(&HR_SPEED_STORE, &memory);
    workout_load_memory(&s_workout, &memory);

    if (xTaskCreate(tick_task, "workout", TICK_TASK_STACK, NULL, TICK_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

workout_start_result_t workout_service_start(const workout_plan_t *plan)
{
    treadlink_config_t config = settings_get();
    const workout_limits_t limits = {
        .speed_max_kmh = config.speed_max_kmh,
        .speed_min_kmh = config.speed_min_kmh,
        .hr_max_bpm = config.hr_max_bpm,
    };
    bool has_control = ftms_cmd_has_control();

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    workout_start_result_t result = workout_start(&s_workout, plan, &limits, has_control, event_log_now_ms());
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
    workout_on_telemetry(&s_workout, &telemetry, event_log_now_ms());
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
    workout_status_t status = workout_get_status(&s_workout, event_log_now_ms());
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

#include "workout_service.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "settings.h"
#include "event_log.h"
#include "hr_speed_store.h"
#include "nvs_blob.h"
#include "esp_random.h"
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
// Describes s_trace, so only a successful start changes it; 0 = no workout yet
static uint64_t s_workout_id;

static const hr_speed_store_t HR_SPEED_STORE = {
    .io = { .blob_get = nvs_blob_get, .blob_set = nvs_blob_set, .ctx = NULL },
    .log = event_log_text,
};

// A refused command (no treadmill control) must not vanish silently, above all a safety one
static void log_refused(char level, esp_err_t err, const char *what)
{
    if (err == ESP_OK) return;
    event_log(level, "Bieżnia nie dostała komendy %s: %s", what, esp_err_to_name(err));
}

static void send_regulated_speed(float speed_kmh, void *ctx)
{
    log_refused('W', ftms_cmd_set_speed(speed_kmh, CMDQ_NORMAL), "prędkości");
}

static void send_protective_speed(float speed_kmh, void *ctx)
{
    log_refused('E', ftms_cmd_set_speed(speed_kmh, CMDQ_SAFETY), "prędkości");
}

static void send_stop(void *ctx)
{
    log_refused('E', ftms_cmd_stop(), "Stop");
}

// The workout calls it from tick and telemetry, so already under s_mutex
static void record_trace_row(const workout_trace_sample_t *sample, void *ctx)
{
    workout_trace_record(&s_trace, sample);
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
        .regulate_speed = send_regulated_speed, .protect_speed = send_protective_speed,
        .stop = send_stop, .log = event_log_text,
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

// 0 is reserved for "no workout yet"
static uint64_t draw_workout_id(void)
{
    uint64_t id;
    do {
        esp_fill_random(&id, sizeof(id));
    } while (id == 0);
    return id;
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
        s_workout_id = draw_workout_id();
    }
    xSemaphoreGive(s_mutex);
    return result;
}

static bool is_before_end(workout_state_t state)
{
    return state == WORKOUT_ARMED || state == WORKOUT_RUNNING || state == WORKOUT_HR_LOST ||
           state == WORKOUT_HR_HIGH;
}

// One lock, so no tick or telemetry queues a command between the two calls
void workout_service_stop(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    // The cancel goes first, because after workout_stop it would drop the minimum speed command.
    // After the end a command that slows or stops the belt may still wait, and nobody would send
    // it again, so it stays. Accepted limit: a stop in armed can drop the unconfirmed minimum
    // speed of the previous workout (stop, new start and stop before the treadmill confirms it)
    if (is_before_end(workout_get_status(&s_workout, event_log_now_ms()).state)) ftms_cmd_cancel_pending();
    workout_stop(&s_workout);
    xSemaphoreGive(s_mutex);
}

void workout_service_on_telemetry(const ftms_treadmill_data_t *ftms, const telemetry_sample_t *sample)
{
    const workout_telemetry_t telemetry = {
        .speed_kmh = sample->speed_kmh,
        .distance_m = sample->distance_m,
        .hr_bpm = ftms->has_hr ? ftms->hr_bpm : 0,
        .elapsed_s = ftms->elapsed_s,
        .has_elapsed = ftms->has_elapsed,
        .belt_stopped = sample->belt_stopped,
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

uint64_t workout_service_workout_id(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint64_t id = s_workout_id;
    xSemaphoreGive(s_mutex);
    return id;
}

// One lock, so no start puts the plan of one workout next to the id of another
uint64_t workout_service_copy_plan(workout_started_plan_t *started)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint64_t id = s_workout_id;
    if (id != 0) workout_copy_started_plan(&s_workout, started);
    xSemaphoreGive(s_mutex);
    return id;
}

uint16_t workout_service_trace_rows(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint16_t rows = workout_trace_count(&s_trace);
    xSemaphoreGive(s_mutex);
    return rows;
}

uint16_t workout_service_write_trace_csv(uint16_t first, char *buf, size_t size)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint16_t written = workout_trace_write_csv(&s_trace, first, buf, size);
    xSemaphoreGive(s_mutex);
    return written;
}

#include "ftms_cmd.h"
#include "ftms_client_internal.h"
#include "ftms_cp.h"
#include "ftms_gatt.h"
#include "ftms_parse.h"
#include "telemetry_service.h"
#include "event_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#define TICK_PERIOD_MS 500
#define TICK_TASK_STACK 3072
#define TICK_TASK_PRIORITY 5

static SemaphoreHandle_t s_mutex;
static cmdq_t s_queue;
static ftms_cp_t s_cp;
static TimerHandle_t s_tick_timer;
static TaskHandle_t s_tick_task_handle;

static bool cp_write(const ftms_cp_frame_t *frame, void *ctx)
{
    (void)ctx;
    return ftms_gatt_cp_write(frame->bytes, frame->len);
}

// ftms_cp calls it with s_mutex held: the close only starts here and the disconnect
// arrives as a separate event
static bool cp_close_link(void *ctx)
{
    (void)ctx;
    return ftms_client_terminate_link() == ESP_OK;
}

static bool send_frame(ftms_cp_frame_t frame)
{
    ftms_cp_on_command_sent(&s_cp, &frame);
    return cp_write(&frame, NULL);
}

// cmdq calls it with s_mutex held
static bool write_command(const cmdq_command_t *cmd, void *ctx)
{
    if (ftms_cp_control(&s_cp) != FTMS_CP_GRANTED) {
        return false;
    }
    switch (cmd->kind) {
    case CMDQ_SET_SPEED:
        return send_frame(ftms_cp_encode_speed(telemetry_service_to_treadmill_units(cmd->speed_kmh)));
    case CMDQ_SET_INCLINE:
        return send_frame(ftms_cp_encode_incline(cmd->incline_01pct));
    case CMDQ_START:
        return send_frame(ftms_cp_encode_start());
    case CMDQ_STOP:
        return send_frame(ftms_cp_encode_stop());
    }
    return false;
}

static void on_cp_ready(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    ftms_cp_on_ready(&s_cp, event_log_now_ms());
    xSemaphoreGive(s_mutex);
}

static void on_cp_speed_range(const uint8_t *data, size_t len)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint32_t now_ms = event_log_now_ms();
    uint16_t max_units;
    if (ftms_parse_speed_range_max(data, (uint16_t)len, &max_units)) {
        ftms_cp_on_speed_range(&s_cp, max_units, now_ms);
    } else {
        ftms_cp_on_ready(&s_cp, now_ms);
    }
    xSemaphoreGive(s_mutex);
}

static void on_cp_missing(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    ftms_cp_on_missing(&s_cp);
    xSemaphoreGive(s_mutex);
}

static void on_cp_indication(const uint8_t *data, size_t len)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    ftms_cp_on_indication(&s_cp, (ftms_cp_indication_t){ .data = data, .len = len },
                          event_log_now_ms());
    xSemaphoreGive(s_mutex);
}

static void on_write_done(bool ok)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint32_t now_ms = event_log_now_ms();
    if (!ftms_cp_on_write_done(&s_cp, ok, now_ms)) {
        cmdq_on_write_done(&s_queue, now_ms);
    }
    xSemaphoreGive(s_mutex);
}

// Tick task — runs Control Point writes on its own stack (not timer service task)
static void tick_task(void *arg)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        uint32_t now = event_log_now_ms();
        cmdq_tick(&s_queue, now);
        ftms_cp_tick(&s_cp, now);
        xSemaphoreGive(s_mutex);
    }
}

static void tick_timer_cb(TimerHandle_t timer)
{
    xTaskNotifyGive(s_tick_task_handle);
}

esp_err_t ftms_cmd_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const cmdq_io_t io = { .write = write_command, .log = event_log_text, .ctx = NULL };
    cmdq_init(&s_queue, &io);
    const ftms_cp_io_t cp_io = {
        .write = cp_write,
        .log = event_log_text,
        .close_link = cp_close_link,
        .ctx = NULL,
    };
    ftms_cp_init(&s_cp, &cp_io);
    const ftms_gatt_cp_events_t cp_events = {
        .on_ready = on_cp_ready,
        .on_speed_range = on_cp_speed_range,
        .on_missing = on_cp_missing,
        .on_indication = on_cp_indication,
        .on_write_done = on_write_done,
    };
    ftms_gatt_set_cp_events(&cp_events);

    if (xTaskCreate(tick_task, "ftms_cmd", TICK_TASK_STACK, NULL, TICK_TASK_PRIORITY, &s_tick_task_handle) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    s_tick_timer = xTimerCreate("ftms_cmd", pdMS_TO_TICKS(TICK_PERIOD_MS),
                                pdTRUE, NULL, tick_timer_cb);
    if (s_tick_timer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    xTimerStart(s_tick_timer, 0);
    return ESP_OK;
}

static esp_err_t push(cmdq_command_t cmd)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (ftms_cp_control(&s_cp) != FTMS_CP_GRANTED) {
        xSemaphoreGive(s_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    cmdq_push(&s_queue, cmd, event_log_now_ms());
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

esp_err_t ftms_cmd_set_speed(float speed_kmh, cmdq_priority_t priority)
{
    return push((cmdq_command_t){ .kind = CMDQ_SET_SPEED, .priority = priority,
                                  .speed_kmh = speed_kmh });
}

esp_err_t ftms_cmd_stop(void)
{
    return push((cmdq_command_t){ .kind = CMDQ_STOP, .priority = CMDQ_SAFETY });
}

esp_err_t ftms_cmd_set_incline(int16_t incline_01pct)
{
    return push((cmdq_command_t){ .kind = CMDQ_SET_INCLINE, .priority = CMDQ_NORMAL,
                                  .incline_01pct = incline_01pct });
}

esp_err_t ftms_cmd_start(void)
{
    return push((cmdq_command_t){ .kind = CMDQ_START, .priority = CMDQ_NORMAL });
}

bool ftms_cmd_has_control(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool granted = ftms_cp_control(&s_cp) == FTMS_CP_GRANTED;
    xSemaphoreGive(s_mutex);
    return granted;
}

ftms_cp_status_t ftms_cmd_control_status(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    ftms_cp_status_t status = ftms_cp_status(&s_cp, event_log_now_ms());
    xSemaphoreGive(s_mutex);
    return status;
}

void ftms_cmd_on_telemetry(float speed_kmh, bool belt_stopped)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_on_telemetry(&s_queue, speed_kmh, belt_stopped);
    xSemaphoreGive(s_mutex);
}

// The write in progress never reports write_done after a disconnect
void ftms_cmd_on_disconnect(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_reset(&s_queue);
    ftms_cp_reset(&s_cp);
    xSemaphoreGive(s_mutex);
}

void ftms_cmd_cancel_pending(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_cancel_pending(&s_queue);
    xSemaphoreGive(s_mutex);
}

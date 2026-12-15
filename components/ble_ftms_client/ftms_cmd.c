#include "ftms_cmd.h"
#include "ble_ftms_client.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#define TICK_PERIOD_MS 500
#define TICK_TASK_STACK 3072
#define TICK_TASK_PRIORITY 5

static SemaphoreHandle_t s_mutex;
static cmdq_t s_queue;
static TimerHandle_t s_tick_timer;
static TaskHandle_t s_tick_task_handle;
static void (*s_web_log_fn)(char level, const char *fmt, ...);

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool write_command(const cmdq_command_t *cmd, void *ctx)
{
    switch (cmd->kind) {
    case CMDQ_SET_SPEED:
        return ftms_client_set_target_speed(cmd->speed_kmh) == ESP_OK;
    case CMDQ_SET_INCLINE:
        return ftms_client_set_target_incline(cmd->incline_01pct) == ESP_OK;
    case CMDQ_START:
        return ftms_client_start_treadmill() == ESP_OK;
    case CMDQ_STOP:
        return ftms_client_stop_treadmill() == ESP_OK;
    }
    return false;
}

static void log_to_web(char level, const char *text, void *ctx)
{
    if (s_web_log_fn) {
        s_web_log_fn(level, "%s", text);
    }
}

static void on_write_done(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_on_write_done(&s_queue, now_ms());
    xSemaphoreGive(s_mutex);
}

// Tick task — runs Control Point writes on its own stack (not timer service task)
static void tick_task(void *arg)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        cmdq_tick(&s_queue, now_ms());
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
    const cmdq_io_t io = { .write = write_command, .log = log_to_web, .ctx = NULL };
    cmdq_init(&s_queue, &io);
    ftms_client_set_cmd_write_cb(on_write_done);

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

void ftms_cmd_set_log_cb(void (*fn)(char, const char *, ...))
{
    s_web_log_fn = fn;
}

static esp_err_t push(cmdq_command_t cmd)
{
    if (!ftms_client_has_control()) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_push(&s_queue, cmd, now_ms());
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

void ftms_cmd_on_telemetry(float speed_kmh, uint16_t elapsed_s)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_on_telemetry(&s_queue, speed_kmh, elapsed_s, now_ms());
    xSemaphoreGive(s_mutex);
}

// The write in progress never reports write_done after a disconnect
void ftms_cmd_on_disconnect(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_reset(&s_queue);
    xSemaphoreGive(s_mutex);
}

void ftms_cmd_cancel_pending(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cmdq_cancel_pending(&s_queue);
    xSemaphoreGive(s_mutex);
}

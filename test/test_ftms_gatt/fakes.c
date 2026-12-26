#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "fakes.h"
#include "event_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "host/ble_gatt.h"
#include "telemetry_service.h"
#include "../../components/ble_ftms_client/ftms_client_internal.h"

#define MAX_PROCEDURES 8
#define FAKE_MTU 247

fake_treadmill_t s_treadmill;
gatt_write_t s_gatt_writes[MAX_RECORDED];
int s_gatt_write_count;
uint16_t s_read_handles[MAX_RECORDED];
int s_read_count;
bool s_link_up;
int s_terminate_link_calls;
uint32_t s_now_ms;
char s_log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
int s_log_count;

// --- Fake treadmill ---

static const uint16_t SERVICE_START_HANDLE = 1;
static const uint16_t SERVICE_END_HANDLE = CONTROL_POINT_CCCD_HANDLE;
// Declaration handle and UUID; the value handle follows the declaration
static const struct {
    uint16_t def_handle;
    uint16_t uuid;
} CHARACTERISTICS[] = {
    { TREADMILL_DATA_HANDLE - 1, 0x2ACD },
    { SPEED_RANGE_HANDLE - 1, 0x2AD4 },
    { CONTROL_POINT_HANDLE - 1, 0x2AD9 },
};
static const uint16_t CCCD_HANDLES[] = { TREADMILL_DATA_CCCD_HANDLE, CONTROL_POINT_CCCD_HANDLE };

// --- GATT procedures ---

typedef enum { PROC_MTU, PROC_SERVICE, PROC_CHARACTERISTICS, PROC_DESCRIPTORS, PROC_WRITE, PROC_READ } proc_kind_t;

typedef struct {
    proc_kind_t kind;
    uint16_t conn_handle;
    // Search range of a discovery; the attribute of a write or a read
    uint16_t start_handle;
    uint16_t end_handle;
    union {
        ble_gatt_mtu_fn *mtu;
        ble_gatt_disc_svc_fn *service;
        ble_gatt_chr_fn *characteristic;
        ble_gatt_dsc_fn *descriptor;
        ble_gatt_attr_fn *attribute;
    } cb;
    void *arg;
} proc_t;

static proc_t s_procs[MAX_PROCEDURES];
static int s_proc_count;

static int start_procedure(proc_t proc)
{
    if (!s_link_up) {
        return BLE_HS_ENOTCONN;
    }
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(MAX_PROCEDURES, s_proc_count, "too many GATT procedures");
    s_procs[s_proc_count++] = proc;
    return 0;
}

static proc_t take_procedure(int index)
{
    proc_t proc = s_procs[index];
    s_proc_count--;
    memmove(&s_procs[index], &s_procs[index + 1], (size_t)(s_proc_count - index) * sizeof(proc_t));
    return proc;
}

// The end of a discovery (BLE_HS_EDONE) and every failure: a status without a payload
static void report_status(const proc_t *proc, uint16_t status)
{
    const struct ble_gatt_error error = { .status = status };
    switch (proc->kind) {
    case PROC_MTU:
        proc->cb.mtu(proc->conn_handle, &error, 0, proc->arg);
        break;
    case PROC_SERVICE:
        proc->cb.service(proc->conn_handle, &error, NULL, proc->arg);
        break;
    case PROC_CHARACTERISTICS:
        proc->cb.characteristic(proc->conn_handle, &error, NULL, proc->arg);
        break;
    case PROC_DESCRIPTORS:
        proc->cb.descriptor(proc->conn_handle, &error, proc->start_handle, NULL, proc->arg);
        break;
    case PROC_WRITE:
    case PROC_READ:
        proc->cb.attribute(proc->conn_handle, &error, NULL, proc->arg);
        break;
    }
}

static const struct ble_gatt_error NO_ERROR = { .status = 0 };

static void answer_service(const proc_t *proc)
{
    const struct ble_gatt_svc service = {
        .start_handle = SERVICE_START_HANDLE,
        .end_handle = SERVICE_END_HANDLE,
    };
    proc->cb.service(proc->conn_handle, &NO_ERROR, &service, proc->arg);
    report_status(proc, BLE_HS_EDONE);
}

static void answer_characteristics(const proc_t *proc)
{
    for (size_t i = 0; i < sizeof(CHARACTERISTICS) / sizeof(CHARACTERISTICS[0]); i++) {
        if (CHARACTERISTICS[i].uuid == 0x2AD4 && !s_treadmill.has_speed_range) {
            continue;
        }
        const struct ble_gatt_chr chr = {
            .def_handle = CHARACTERISTICS[i].def_handle,
            .val_handle = CHARACTERISTICS[i].def_handle + 1,
            .uuid.u16 = BLE_UUID16_INIT(CHARACTERISTICS[i].uuid),
        };
        proc->cb.characteristic(proc->conn_handle, &NO_ERROR, &chr, proc->arg);
    }
    report_status(proc, BLE_HS_EDONE);
}

static void answer_descriptors(const proc_t *proc)
{
    for (size_t i = 0; i < sizeof(CCCD_HANDLES) / sizeof(CCCD_HANDLES[0]); i++) {
        if (CCCD_HANDLES[i] <= proc->start_handle || CCCD_HANDLES[i] > proc->end_handle) {
            continue;
        }
        const struct ble_gatt_dsc dsc = {
            .handle = CCCD_HANDLES[i],
            .uuid.u16 = BLE_UUID16_INIT(BLE_GATT_DSC_CLT_CFG_UUID16),
        };
        proc->cb.descriptor(proc->conn_handle, &NO_ERROR, proc->start_handle, &dsc, proc->arg);
    }
    report_status(proc, BLE_HS_EDONE);
}

static void answer_read(const proc_t *proc)
{
    if (s_treadmill.read_status != 0) {
        report_status(proc, s_treadmill.read_status);
        return;
    }
    struct os_mbuf om = { .data = s_treadmill.speed_range, .len = s_treadmill.speed_range_len };
    struct ble_gatt_attr attr = { .handle = proc->start_handle, .om = &om };
    proc->cb.attribute(proc->conn_handle, &NO_ERROR, &attr, proc->arg);
}

static void answer(const proc_t *proc)
{
    switch (proc->kind) {
    case PROC_MTU:
        proc->cb.mtu(proc->conn_handle, &NO_ERROR, FAKE_MTU, proc->arg);
        break;
    case PROC_SERVICE:
        answer_service(proc);
        break;
    case PROC_CHARACTERISTICS:
        answer_characteristics(proc);
        break;
    case PROC_DESCRIPTORS:
        answer_descriptors(proc);
        break;
    case PROC_WRITE:
        report_status(proc, 0);
        break;
    case PROC_READ:
        answer_read(proc);
        break;
    }
}

static bool stays_unanswered(const proc_t *proc)
{
    return proc->kind == PROC_READ && s_treadmill.read_never_answers;
}

void host_run(void)
{
    int index = 0;
    while (index < s_proc_count) {
        if (stays_unanswered(&s_procs[index])) {
            index++;
            continue;
        }
        const proc_t proc = take_procedure(index);
        answer(&proc);
        index = 0;
    }
}

void fail_pending_procedures(void)
{
    s_link_up = false;
    while (s_proc_count > 0) {
        const proc_t proc = take_procedure(0);
        report_status(&proc, BLE_HS_ENOTCONN);
    }
}

int ble_gattc_exchange_mtu(uint16_t conn_handle, ble_gatt_mtu_fn *cb, void *cb_arg)
{
    return start_procedure((proc_t){ .kind = PROC_MTU, .conn_handle = conn_handle,
                                     .cb.mtu = cb, .arg = cb_arg });
}

int ble_gattc_disc_svc_by_uuid(uint16_t conn_handle, const ble_uuid_t *uuid,
                               ble_gatt_disc_svc_fn *cb, void *cb_arg)
{
    TEST_ASSERT_EQUAL_HEX16(0x1826, ble_uuid_u16(uuid));
    return start_procedure((proc_t){ .kind = PROC_SERVICE, .conn_handle = conn_handle,
                                     .cb.service = cb, .arg = cb_arg });
}

int ble_gattc_disc_all_chrs(uint16_t conn_handle, uint16_t start_handle, uint16_t end_handle,
                            ble_gatt_chr_fn *cb, void *cb_arg)
{
    return start_procedure((proc_t){ .kind = PROC_CHARACTERISTICS, .conn_handle = conn_handle,
                                     .start_handle = start_handle, .end_handle = end_handle,
                                     .cb.characteristic = cb, .arg = cb_arg });
}

int ble_gattc_disc_all_dscs(uint16_t conn_handle, uint16_t start_handle, uint16_t end_handle,
                            ble_gatt_dsc_fn *cb, void *cb_arg)
{
    return start_procedure((proc_t){ .kind = PROC_DESCRIPTORS, .conn_handle = conn_handle,
                                     .start_handle = start_handle, .end_handle = end_handle,
                                     .cb.descriptor = cb, .arg = cb_arg });
}

int ble_gattc_write_flat(uint16_t conn_handle, uint16_t attr_handle, const void *data,
                         uint16_t data_len, ble_gatt_attr_fn *cb, void *cb_arg)
{
    int rc = start_procedure((proc_t){ .kind = PROC_WRITE, .conn_handle = conn_handle,
                                       .start_handle = attr_handle,
                                       .cb.attribute = cb, .arg = cb_arg });
    if (rc != 0) {
        return rc;
    }
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(MAX_RECORDED, s_gatt_write_count, "too many GATT writes");
    gatt_write_t *write = &s_gatt_writes[s_gatt_write_count++];
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(sizeof(write->bytes), data_len);
    write->handle = attr_handle;
    write->len = data_len;
    memcpy(write->bytes, data, data_len);
    return 0;
}

int ble_gattc_read(uint16_t conn_handle, uint16_t attr_handle, ble_gatt_attr_fn *cb, void *cb_arg)
{
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(MAX_RECORDED, s_read_count, "too many GATT reads");
    s_read_handles[s_read_count++] = attr_handle;
    if (s_treadmill.read_rc != 0) {
        return s_treadmill.read_rc;
    }
    return start_procedure((proc_t){ .kind = PROC_READ, .conn_handle = conn_handle,
                                     .start_handle = attr_handle,
                                     .cb.attribute = cb, .arg = cb_arg });
}

int ble_uuid_cmp(const ble_uuid_t *uuid1, const ble_uuid_t *uuid2)
{
    return (int)ble_uuid_u16(uuid1) - (int)ble_uuid_u16(uuid2);
}

uint16_t ble_uuid_u16(const ble_uuid_t *uuid)
{
    return ((const ble_uuid16_t *)uuid)->value;
}

int ble_hs_mbuf_to_flat(const struct os_mbuf *om, void *flat, uint16_t max_len, uint16_t *out_copy_len)
{
    (void)out_copy_len;
    if (s_treadmill.mbuf_rc != 0) {
        return s_treadmill.mbuf_rc;
    }
    memcpy(flat, om->data, om->len < max_len ? om->len : max_len);
    return 0;
}

// --- ble_ftms_client.c fakes ---

void ftms_client_set_state(ftms_state_t new_state)
{
    (void)new_state;
}

void ftms_client_discovery_done(void)
{
}

esp_err_t ftms_client_terminate_link(void)
{
    s_terminate_link_calls++;
    return ESP_OK;
}

// --- FreeRTOS fakes ---

static struct mutex_stub {
    bool held;
} s_mutex;
static struct task_stub {
    TaskFunction_t run;
} s_tick_task;
static struct timer_stub {
    int unused;
} s_timer;
static jmp_buf s_tick_pass_done;
static int s_notify_takes;

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    s_mutex.held = false;
    return &s_mutex;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks)
{
    (void)ticks;
    TEST_ASSERT_FALSE_MESSAGE(mutex->held, "mutex taken while held");
    mutex->held = true;
    return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex)
{
    mutex->held = false;
    return pdTRUE;
}

bool mutex_is_held(void)
{
    return s_mutex.held;
}

BaseType_t xTaskCreate(TaskFunction_t task, const char *name, uint32_t stack_depth, void *arg,
                       UBaseType_t priority, TaskHandle_t *created_task)
{
    (void)name;
    (void)stack_depth;
    (void)arg;
    (void)priority;
    s_tick_task.run = task;
    *created_task = &s_tick_task;
    return pdPASS;
}

BaseType_t xTaskNotifyGive(TaskHandle_t task)
{
    (void)task;
    return pdTRUE;
}

// The task loop waits here: the first wait of a pass returns, the second ends the pass
uint32_t ulTaskNotifyTake(BaseType_t clear_on_exit, TickType_t ticks_to_wait)
{
    (void)clear_on_exit;
    (void)ticks_to_wait;
    if (s_notify_takes++ > 0) {
        longjmp(s_tick_pass_done, 1);
    }
    return 1;
}

void run_tick(void)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(s_tick_task.run, "tick task not created");
    s_notify_takes = 0;
    if (setjmp(s_tick_pass_done) == 0) {
        s_tick_task.run(NULL);
    }
}

TimerHandle_t xTimerCreate(const char *name, TickType_t period, BaseType_t auto_reload,
                           void *timer_id, TimerCallbackFunction_t callback)
{
    (void)name;
    (void)period;
    (void)auto_reload;
    (void)timer_id;
    (void)callback;
    return &s_timer;
}

BaseType_t xTimerStart(TimerHandle_t timer, TickType_t ticks_to_wait)
{
    (void)timer;
    (void)ticks_to_wait;
    return pdTRUE;
}

// --- Clock, event log and telemetry fakes ---

uint32_t event_log_now_ms(void)
{
    return s_now_ms;
}

void event_log_text(char level, const char *text, void *ctx)
{
    (void)level;
    (void)ctx;
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(MAX_RECORDED, s_log_count, "too many log entries");
    snprintf(s_log_texts[s_log_count++], LOG_TEXT_SIZE, "%s", text);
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

uint16_t telemetry_service_to_treadmill_units(float speed_kmh)
{
    return (uint16_t)(speed_kmh * 100.0f + 0.5f);
}

void fakes_reset(void)
{
    s_treadmill = (fake_treadmill_t){
        .has_speed_range = true,
        // minimum 0, maximum 16.00 km/h, step 0.10 km/h
        .speed_range = { 0x00, 0x00, 0x40, 0x06, 0x0A, 0x00 },
        .speed_range_len = 6,
    };
    s_proc_count = 0;
    s_gatt_write_count = 0;
    s_read_count = 0;
    s_link_up = false;
    s_terminate_link_calls = 0;
    s_now_ms = 0;
    s_log_count = 0;
    s_tick_task.run = NULL;
}

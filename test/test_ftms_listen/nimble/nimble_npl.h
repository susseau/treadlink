#pragma once

#include <stdbool.h>
#include <stdint.h>

// Native stand-in for the NimBLE porting layer: the event queue and the callout are fakes of
// test_main.c, which runs the queued events and fires the callout on demand

typedef uint32_t ble_npl_time_t;
typedef int ble_npl_error_t;

struct ble_npl_event;
typedef void ble_npl_event_fn(struct ble_npl_event *ev);

struct ble_npl_event {
    ble_npl_event_fn *fn;
    void *arg;
};

#define BLE_NPL_EVENTQ_CAPACITY 8

struct ble_npl_eventq {
    struct ble_npl_event *events[BLE_NPL_EVENTQ_CAPACITY];
    int count;
};

struct ble_npl_callout {
    struct ble_npl_event ev;
    struct ble_npl_eventq *evq;
    ble_npl_time_t ticks;
    bool active;
};

void ble_npl_event_init(struct ble_npl_event *ev, ble_npl_event_fn *fn, void *arg);
void ble_npl_eventq_put(struct ble_npl_eventq *evq, struct ble_npl_event *ev);

int ble_npl_callout_init(struct ble_npl_callout *co, struct ble_npl_eventq *evq,
                         ble_npl_event_fn *ev_cb, void *ev_arg);
ble_npl_error_t ble_npl_callout_reset(struct ble_npl_callout *co, ble_npl_time_t ticks);
void ble_npl_callout_stop(struct ble_npl_callout *co);
bool ble_npl_callout_is_active(struct ble_npl_callout *co);
ble_npl_time_t ble_npl_time_ms_to_ticks32(uint32_t ms);

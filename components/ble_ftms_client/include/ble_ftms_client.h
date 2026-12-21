#pragma once

#include "esp_err.h"
#include "ftms_parse.h"
#include <stdint.h>
#include <stdbool.h>

#define FTMS_MAX_SCAN_RESULTS 10

typedef enum {
    FTMS_STATE_IDLE = 0,
    FTMS_STATE_SCANNING,
    FTMS_STATE_DISCOVERING,
    FTMS_STATE_SUBSCRIBING,
    FTMS_STATE_STREAMING,
    FTMS_STATE_RECONNECTING, // listening: a connect pending or the pause before it resumes
} ftms_state_t;

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    char name[32];
    int8_t rssi;
} ftms_scan_result_t;

typedef void (*ftms_data_cb_t)(const ftms_treadmill_data_t *data);
typedef void (*ftms_conn_cb_t)(bool connected);
typedef void (*ftms_scan_cb_t)(const ftms_scan_result_t *result);
// Gets the new state after every actual change; ftms_client_get_state() already returns it.
// Runs in the task that made the change (NimBLE host or an HTTP handler),
// so it must not block. It runs holding the state lock (not recursive): calling anything
// that changes the client state, or ftms_client_resend_state, from it hangs the task.
typedef void (*ftms_state_cb_t)(ftms_state_t state);

esp_err_t ftms_client_init(ftms_data_cb_t data_cb, ftms_conn_cb_t conn_cb);
void ftms_client_set_scan_cb(ftms_scan_cb_t cb);
void ftms_client_set_state_cb(ftms_state_cb_t cb);
// Calls the state callback with the current state, in order with the reports of changes;
// only after ftms_client_init
void ftms_client_resend_state(void);
// Asks for a scan, which first ends a listen: ESP_OK means the request was taken, the outcome
// shows in the state and the event log. ESP_ERR_INVALID_STATE when a treadmill is connected.
esp_err_t ftms_client_scan_start(void);
esp_err_t ftms_client_scan_stop(void);
// Asks to listen for the saved treadmill: the connection comes with its first advertisement.
// ESP_FAIL when a treadmill is connected.
esp_err_t ftms_client_connect(const uint8_t addr[6], uint8_t addr_type);
// Valid in the connect callback: true when this connection starts a new session (boot or panel connect, also after failed attempts); false for reconnect after a working link was lost
bool ftms_client_connection_is_new(void);
// Skips the pause after a refused or ended listen; keeps the workout distance.
// ESP_ERR_INVALID_STATE outside FTMS_STATE_RECONNECTING.
esp_err_t ftms_client_reconnect_now(void);
// Asks to close the link, or to end the listen or scan, and to stop returning to the treadmill:
// always ESP_OK, the outcome shows in the state and the event log
esp_err_t ftms_client_disconnect(void);
bool ftms_client_is_connected(void);
ftms_state_t ftms_client_get_state(void);

const ftms_scan_result_t *ftms_client_get_scan_results(uint8_t *count);
void ftms_client_clear_scan_results(void);
uint16_t ftms_client_get_reconnect_attempts(void);

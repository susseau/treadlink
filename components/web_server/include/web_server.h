#pragma once

#include "esp_err.h"
#include "ftms_parse.h"

typedef void (*web_simulate_cb_t)(const ftms_treadmill_data_t *ftms);

esp_err_t web_server_start(void);
void web_server_set_simulate_callback(web_simulate_cb_t cb);

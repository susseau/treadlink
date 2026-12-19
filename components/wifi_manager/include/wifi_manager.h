#pragma once

#include "esp_err.h"
#include <stdbool.h>

#include "config_model.h"
#include "wifi_policy.h"

// Brings up the device network chosen in config (AP or STA) with mDNS.
// Returns the first esp_wifi/esp_netif error; never aborts the device.
esp_err_t wifi_manager_start(const treadlink_config_t *config);
// The panel and the next OTA upload can reach the device:
// AP mode, STA with an IP, or STA with the fallback AP on
bool wifi_manager_network_ready(void);
// STA mode has had no IP for 30 s and the TreadLink AP runs beside it
bool wifi_manager_ap_fallback_active(void);
wifi_state_t wifi_manager_state(void);
// SSID of the STA network from the settings at startup; "" in AP mode, never NULL
const char *wifi_manager_sta_ssid(void);

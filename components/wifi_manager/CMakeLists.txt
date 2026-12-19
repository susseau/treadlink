idf_component_register(
    SRCS "wifi_manager.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_netif esp_event config_model wifi_policy
    PRIV_REQUIRES espressif__mdns event_log
)

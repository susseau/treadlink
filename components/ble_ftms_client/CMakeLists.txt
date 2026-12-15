idf_component_register(
    SRCS "ble_ftms_client.c" "ftms_cmd.c"
    INCLUDE_DIRS "include"
    REQUIRES bt data_bridge config_store ftms_parse speed_limits cmd_queue esp_timer
)

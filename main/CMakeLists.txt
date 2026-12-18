idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES event_log ble_common ble_ftms_client ble_rsc_server telemetry_service
             wifi_manager web_server led_status config_store workout_service app_update
)

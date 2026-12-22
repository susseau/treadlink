idf_component_register(
    SRCS "main.c" "image_confirmation.c"
    INCLUDE_DIRS "."
    REQUIRES event_log ble_common ble_ftms_client ble_rsc_server telemetry_service
             wifi_manager web_server led_status device_status settings workout_service app_update
)

idf_component_register(
    SRCS "device_status.c" "device_status_reader.c"
    INCLUDE_DIRS "include"
    REQUIRES led_status wifi_policy treadmill_telemetry ftms_cp
    PRIV_REQUIRES ble_ftms_client ble_rsc_server wifi_manager telemetry_service
)

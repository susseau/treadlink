idf_component_register(
    SRCS "hr_speed_store.c" "workout_service.c"
    INCLUDE_DIRS "include"
    REQUIRES event_log workout workout_trace ftms_parse treadmill_telemetry ble_ftms_client settings
)

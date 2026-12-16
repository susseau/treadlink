idf_component_register(
    SRCS "workout_service.c"
    INCLUDE_DIRS "include"
    REQUIRES workout workout_trace hr_regulator ble_ftms_client config_store esp_timer
)

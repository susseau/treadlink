idf_component_register(
    SRCS "telemetry_service.c"
    INCLUDE_DIRS "include"
    REQUIRES treadmill_telemetry app_log settings
)

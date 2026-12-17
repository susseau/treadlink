idf_component_register(
    SRCS "treadmill_telemetry.c" "rsc_measurement.c"
    INCLUDE_DIRS "include"
    REQUIRES ftms_parse config_model
)

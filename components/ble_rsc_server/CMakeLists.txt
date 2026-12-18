idf_component_register(
    SRCS "ble_rsc_server.c"
    INCLUDE_DIRS "include"
    REQUIRES bt treadmill_telemetry event_log rsc_adv_policy
)

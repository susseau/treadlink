idf_component_register(
    SRCS "ble_ftms_client.c" "ftms_cmd.c" "ftms_scan.c" "ftms_state.c" "ftms_gatt.c" "ftms_listen.c"
    INCLUDE_DIRS "include"
    REQUIRES event_log bt telemetry_service ftms_parse cmd_queue ftms_cp reconnect_policy
)

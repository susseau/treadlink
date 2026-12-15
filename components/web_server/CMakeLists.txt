idf_component_register(
    SRCS "web_server.c" "web_log.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server json config_store ble_ftms_client data_bridge speed_limits
)

# index.html.gz is produced by tools/panel_gzip.py (PlatformIO pre-script)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/index.html.gz" BINARY)

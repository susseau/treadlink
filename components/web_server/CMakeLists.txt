idf_component_register(
    SRCS "web_server.c" "control_api.c" "workout_api.c" "treadmill_api.c" "http_api.c" "config_api.c" "ota_api.c" "pwa_assets.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server json api_json settings ble_ftms_client telemetry_service treadmill_limits workout_service event_log wifi_manager
             device_status ftms_parse wifi_policy config_model workout_trace
             app_update esp_app_format
)

# The .gz files are produced by tools/panel_gzip.py (PlatformIO pre-script)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/index.html.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/panel.css.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/app.js.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/tablet.html.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/theme.css.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/tablet.css.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/before-workout.css.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/workout-chart.css.gz" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_SOURCE_DIR}/.pio/panel/tablet.js.gz" BINARY)

# App manifest, icons and fonts are embedded as they are: the manifest and favicons are small,
# PNG and woff2 are already compressed
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/manifest.webmanifest" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/icon-192.png" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/icon-512.png" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/favicon.svg" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/favicon.ico" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/tablet/fonts/barlow-latin-500.woff2" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/tablet/fonts/barlow-latin-600.woff2" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/tablet/fonts/barlow-latin-ext-500.woff2" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/tablet/fonts/barlow-latin-ext-600.woff2" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/tablet/fonts/barlow-condensed-latin-600.woff2" BINARY)

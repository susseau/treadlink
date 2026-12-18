idf_component_register(
    SRCS "event_log.c" "event_log_ring.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_timer freertos
)

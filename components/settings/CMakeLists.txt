idf_component_register(
    SRCS "settings_core.c" "settings.c" "nvs_blob.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash config_model
)

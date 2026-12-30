idf_component_register(
    SRCS "api_json.c" "json_integer.c" "workout_plan_json.c" "workout_status_json.c"
    INCLUDE_DIRS "include"
    REQUIRES json workout config_model settings event_log ftms_cp
)

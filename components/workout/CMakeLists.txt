idf_component_register(
    SRCS "hr_speed_memory.c" "speed_jump.c" "step_points.c" "workout.c" "workout_plan.c" "workout_report.c"
    INCLUDE_DIRS "include"
    REQUIRES hr_regulator workout_trace
)

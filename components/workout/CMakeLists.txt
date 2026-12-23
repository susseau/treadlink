idf_component_register(
    SRCS "hr_speed_memory.c" "speed_jump.c" "step_points.c" "workout.c" "workout_console.c" "workout_jump.c" "workout_plan.c" "workout_report.c" "workout_target.c"
    INCLUDE_DIRS "include"
    REQUIRES hr_regulator workout_trace
)

#include <unity.h>
#include "workout_trace.h"

#define CSV_LINE_SIZE 128
#define COPY_CAPACITY 10

static workout_trace_t trace;

void setUp(void)
{
    workout_trace_clear(&trace);
}

void tearDown(void) {}

static workout_trace_row_t row_at(uint16_t t_s)
{
    workout_trace_row_t row = {.t_s = t_s, .state = "running", .hr_bpm = 124, .hr_low = 115, .hr_high = 138, .step = 1};
    return row;
}

static void append_rows(uint16_t row_count)
{
    for (uint16_t i = 1; i <= row_count; i++) {
        workout_trace_row_t row = row_at(i * 5);
        TEST_ASSERT_TRUE(workout_trace_append(&trace, &row));
    }
}

void test_header_matches_spec(void)
{
    TEST_ASSERT_EQUAL_STRING(
        "t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh,step,phase\n",
        WORKOUT_TRACE_CSV_HEADER);
}

void test_full_row_format(void)
{
    workout_trace_row_t row = {
        .t_s = 5, .state = "running", .hr_bpm = 124, .hr_low = 115, .hr_high = 138,
        .has_hr_avg = true, .has_target = true, .has_increments = true,
        .hr_avg_01bpm = 1238, .speed_001kmh = 652, .target_001kmh = 650,
        .dv_p_0001kmh = -12, .dv_i_0001kmh = 7,
        .step = 4, .phase = WORKOUT_TRACE_PHASE_REGULATOR,
    };
    char line[CSV_LINE_SIZE];

    workout_trace_format_csv(&row, line, sizeof line);

    TEST_ASSERT_EQUAL_STRING("5,running,124,123.8,6.52,6.50,115,138,-0.012,0.007,4,regulator\n", line);
}

void test_missing_fields_are_empty(void)
{
    workout_trace_row_t row = {
        .t_s = 10, .state = "hr_lost", .hr_bpm = 0, .hr_low = 115, .hr_high = 138,
        .has_hr_avg = false, .has_target = false, .has_increments = false,
        .speed_001kmh = 160,
        .step = 1, .phase = WORKOUT_TRACE_PHASE_NONE,
    };
    char line[CSV_LINE_SIZE];

    workout_trace_format_csv(&row, line, sizeof line);

    TEST_ASSERT_EQUAL_STRING("10,hr_lost,0,,1.60,,115,138,,,1,\n", line);
}

static void assert_row_with_phase(workout_trace_phase_t phase, const char *expected_line)
{
    workout_trace_row_t row = row_at(5);
    row.phase = phase;
    char line[CSV_LINE_SIZE];

    workout_trace_format_csv(&row, line, sizeof line);

    TEST_ASSERT_EQUAL_STRING(expected_line, line);
}

void test_phase_names(void)
{
    assert_row_with_phase(WORKOUT_TRACE_PHASE_BOOST, "5,running,124,,0.00,,115,138,,,1,boost\n");
    assert_row_with_phase(WORKOUT_TRACE_PHASE_TARGET, "5,running,124,,0.00,,115,138,,,1,target\n");
}

void test_append_counts_rows(void)
{
    workout_trace_row_t copied[COPY_CAPACITY];

    append_rows(3);
    uint16_t copied_count = workout_trace_copy(&trace, (workout_trace_slice_t){.first = 1, .max_rows = 10}, copied);

    TEST_ASSERT_EQUAL_UINT16(3, workout_trace_count(&trace));
    TEST_ASSERT_EQUAL_UINT16(2, copied_count);
    TEST_ASSERT_EQUAL_UINT16(10, copied[0].t_s);
    TEST_ASSERT_EQUAL_UINT16(15, copied[1].t_s);
}

void test_copy_limited_to_max_rows(void)
{
    workout_trace_row_t copied[3] = {[2] = {.t_s = 999}};

    append_rows(5);
    uint16_t copied_count = workout_trace_copy(&trace, (workout_trace_slice_t){.first = 1, .max_rows = 2}, copied);

    TEST_ASSERT_EQUAL_UINT16(2, copied_count);
    TEST_ASSERT_EQUAL_UINT16(10, copied[0].t_s);
    TEST_ASSERT_EQUAL_UINT16(15, copied[1].t_s);
    TEST_ASSERT_EQUAL_UINT16(999, copied[2].t_s);
}

void test_full_buffer_stops_recording(void)
{
    append_rows(1440);
    workout_trace_row_t extra = row_at(7205);

    bool appended = workout_trace_append(&trace, &extra);

    TEST_ASSERT_FALSE(appended);
    TEST_ASSERT_EQUAL_UINT16(1440, workout_trace_count(&trace));
}

void test_clear_empties(void)
{
    workout_trace_row_t copied[COPY_CAPACITY];
    append_rows(1);

    workout_trace_clear(&trace);
    uint16_t copied_count = workout_trace_copy(&trace, (workout_trace_slice_t){.first = 0, .max_rows = 10}, copied);

    TEST_ASSERT_EQUAL_UINT16(0, workout_trace_count(&trace));
    TEST_ASSERT_EQUAL_UINT16(0, copied_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_header_matches_spec);
    RUN_TEST(test_full_row_format);
    RUN_TEST(test_missing_fields_are_empty);
    RUN_TEST(test_phase_names);
    RUN_TEST(test_append_counts_rows);
    RUN_TEST(test_copy_limited_to_max_rows);
    RUN_TEST(test_full_buffer_stops_recording);
    RUN_TEST(test_clear_empties);
    return UNITY_END();
}

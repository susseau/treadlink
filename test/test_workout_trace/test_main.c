// Workout trace buffer and its CSV text; setUp empties the trace, nothing else to clean up.
// Run: pio test -e native -f test_workout_trace
#include <unity.h>
#include "workout_trace.h"

#define CSV_TEXT_SIZE 128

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

static void assert_csv_line(const workout_trace_row_t *row, const char *expected_line)
{
    char text[CSV_TEXT_SIZE];
    workout_trace_clear(&trace);
    TEST_ASSERT_TRUE(workout_trace_append(&trace, row));

    uint16_t written = workout_trace_write_csv(&trace, 0, text, sizeof text);

    TEST_ASSERT_EQUAL_UINT16(1, written);
    TEST_ASSERT_EQUAL_STRING(expected_line, text);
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

    assert_csv_line(&row, "5,running,124,123.8,6.52,6.50,115,138,-0.012,0.007,4,regulator\n");
}

void test_missing_fields_are_empty(void)
{
    workout_trace_row_t row = {
        .t_s = 10, .state = "hr_lost", .hr_bpm = 0, .hr_low = 115, .hr_high = 138,
        .has_hr_avg = false, .has_target = false, .has_increments = false,
        .speed_001kmh = 160,
        .step = 1, .phase = WORKOUT_TRACE_PHASE_NONE,
    };

    assert_csv_line(&row, "10,hr_lost,0,,1.60,,115,138,,,1,\n");
}

static void assert_row_with_phase(workout_trace_phase_t phase, const char *expected_line)
{
    workout_trace_row_t row = row_at(5);
    row.phase = phase;

    assert_csv_line(&row, expected_line);
}

void test_phase_names(void)
{
    assert_row_with_phase(WORKOUT_TRACE_PHASE_BOOST, "5,running,124,,0.00,,115,138,,,1,boost\n");
    assert_row_with_phase(WORKOUT_TRACE_PHASE_TARGET, "5,running,124,,0.00,,115,138,,,1,target\n");
}

void test_csv_starts_at_requested_row(void)
{
    char text[CSV_TEXT_SIZE];
    append_rows(3);

    uint16_t written = workout_trace_write_csv(&trace, 1, text, sizeof text);

    TEST_ASSERT_EQUAL_UINT16(2, written);
    TEST_ASSERT_EQUAL_STRING("10,running,124,,0.00,,115,138,,,1,\n15,running,124,,0.00,,115,138,,,1,\n", text);
}

void test_csv_holds_only_whole_lines(void)
{
    char text[CSV_TEXT_SIZE];
    append_rows(3);

    TEST_ASSERT_EQUAL_UINT16(2, workout_trace_write_csv(&trace, 0, text, 70));
    TEST_ASSERT_EQUAL_STRING("5,running,124,,0.00,,115,138,,,1,\n10,running,124,,0.00,,115,138,,,1,\n", text);

    TEST_ASSERT_EQUAL_UINT16(1, workout_trace_write_csv(&trace, 0, text, 69));
    TEST_ASSERT_EQUAL_STRING("5,running,124,,0.00,,115,138,,,1,\n", text);
}

void test_csv_row_that_does_not_fit_is_not_written(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    append_rows(1);

    TEST_ASSERT_EQUAL_UINT16(0, workout_trace_write_csv(&trace, 0, text, 34));
    TEST_ASSERT_EQUAL_STRING("", text);

    TEST_ASSERT_EQUAL_UINT16(1, workout_trace_write_csv(&trace, 0, text, 35));
    TEST_ASSERT_EQUAL_STRING("5,running,124,,0.00,,115,138,,,1,\n", text);
}

void test_csv_with_zero_size_leaves_buffer_alone(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    append_rows(1);

    uint16_t written = workout_trace_write_csv(&trace, 0, text, 0);

    TEST_ASSERT_EQUAL_UINT16(0, written);
    TEST_ASSERT_EQUAL_CHAR('x', text[0]);
}

void test_csv_past_last_row_is_empty(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    append_rows(1);

    uint16_t written = workout_trace_write_csv(&trace, 1, text, sizeof text);

    TEST_ASSERT_EQUAL_UINT16(0, written);
    TEST_ASSERT_EQUAL_STRING("", text);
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
    char text[CSV_TEXT_SIZE] = "x";
    append_rows(1);

    workout_trace_clear(&trace);
    uint16_t written = workout_trace_write_csv(&trace, 0, text, sizeof text);

    TEST_ASSERT_EQUAL_UINT16(0, workout_trace_count(&trace));
    TEST_ASSERT_EQUAL_UINT16(0, written);
    TEST_ASSERT_EQUAL_STRING("", text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_header_matches_spec);
    RUN_TEST(test_full_row_format);
    RUN_TEST(test_missing_fields_are_empty);
    RUN_TEST(test_phase_names);
    RUN_TEST(test_csv_starts_at_requested_row);
    RUN_TEST(test_csv_holds_only_whole_lines);
    RUN_TEST(test_csv_row_that_does_not_fit_is_not_written);
    RUN_TEST(test_csv_with_zero_size_leaves_buffer_alone);
    RUN_TEST(test_csv_past_last_row_is_empty);
    RUN_TEST(test_full_buffer_stops_recording);
    RUN_TEST(test_clear_empties);
    return UNITY_END();
}

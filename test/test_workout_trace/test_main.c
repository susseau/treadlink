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

static workout_trace_sample_t sample_at(uint16_t t_s)
{
    workout_trace_sample_t sample = {
        .t_s = t_s, .state = "running", .hr_bpm = 124, .hr_low = 115, .hr_high = 138, .step = 1,
    };
    return sample;
}

static void record_samples(uint16_t sample_count)
{
    for (uint16_t i = 1; i <= sample_count; i++) {
        workout_trace_sample_t sample = sample_at(i * 5);
        TEST_ASSERT_TRUE(workout_trace_record(&trace, &sample));
    }
}

static void assert_csv_line(const workout_trace_sample_t *sample, const char *expected_line)
{
    char text[CSV_TEXT_SIZE];
    workout_trace_clear(&trace);
    TEST_ASSERT_TRUE(workout_trace_record(&trace, sample));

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

static workout_trace_sample_t full_sample(void)
{
    workout_trace_sample_t sample = {
        .t_s = 5, .state = "running", .hr_bpm = 124, .hr_low = 115, .hr_high = 138,
        .has_hr_avg = true, .has_target = true, .has_increments = true,
        .hr_avg_bpm = 123.8f, .speed_kmh = 6.52f, .target_kmh = 6.50f,
        .dv_p_kmh = -0.012f, .dv_i_kmh = 0.007f,
        .step = 4, .phase = WORKOUT_TRACE_PHASE_REGULATOR,
    };
    return sample;
}

void test_full_row_format(void)
{
    workout_trace_sample_t sample = full_sample();

    assert_csv_line(&sample, "5,running,124,123.8,6.52,6.50,115,138,-0.012,0.007,4,regulator\n");
}

void test_values_are_rounded_to_column_precision(void)
{
    workout_trace_sample_t sample = full_sample();
    sample.hr_avg_bpm = 123.25f;
    sample.speed_kmh = 6.237f;
    sample.target_kmh = 6.504f;
    sample.dv_p_kmh = -0.0004f;
    sample.dv_i_kmh = 0.0006f;

    assert_csv_line(&sample, "5,running,124,123.3,6.24,6.50,115,138,0.000,0.001,4,regulator\n");
}

void test_missing_fields_are_empty(void)
{
    workout_trace_sample_t sample = {
        .t_s = 10, .state = "hr_lost", .hr_bpm = 0, .hr_low = 115, .hr_high = 138,
        .has_hr_avg = false, .has_target = false, .has_increments = false,
        .speed_kmh = 1.60f,
        .step = 1, .phase = WORKOUT_TRACE_PHASE_NONE,
    };

    assert_csv_line(&sample, "10,hr_lost,0,,1.60,,115,138,,,1,\n");
}

static void assert_row_with_phase(workout_trace_phase_t phase, const char *expected_line)
{
    workout_trace_sample_t sample = sample_at(5);
    sample.phase = phase;

    assert_csv_line(&sample, expected_line);
}

void test_phase_names(void)
{
    assert_row_with_phase(WORKOUT_TRACE_PHASE_BOOST, "5,running,124,,0.00,,115,138,,,1,boost\n");
    assert_row_with_phase(WORKOUT_TRACE_PHASE_TARGET, "5,running,124,,0.00,,115,138,,,1,target\n");
}

void test_csv_starts_at_requested_row(void)
{
    char text[CSV_TEXT_SIZE];
    record_samples(3);

    uint16_t written = workout_trace_write_csv(&trace, 1, text, sizeof text);

    TEST_ASSERT_EQUAL_UINT16(2, written);
    TEST_ASSERT_EQUAL_STRING("10,running,124,,0.00,,115,138,,,1,\n15,running,124,,0.00,,115,138,,,1,\n", text);
}

void test_csv_holds_only_whole_lines(void)
{
    char text[CSV_TEXT_SIZE];
    record_samples(3);

    TEST_ASSERT_EQUAL_UINT16(2, workout_trace_write_csv(&trace, 0, text, 70));
    TEST_ASSERT_EQUAL_STRING("5,running,124,,0.00,,115,138,,,1,\n10,running,124,,0.00,,115,138,,,1,\n", text);

    TEST_ASSERT_EQUAL_UINT16(1, workout_trace_write_csv(&trace, 0, text, 69));
    TEST_ASSERT_EQUAL_STRING("5,running,124,,0.00,,115,138,,,1,\n", text);
}

void test_csv_row_that_does_not_fit_is_not_written(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    record_samples(1);

    TEST_ASSERT_EQUAL_UINT16(0, workout_trace_write_csv(&trace, 0, text, 34));
    TEST_ASSERT_EQUAL_STRING("", text);

    TEST_ASSERT_EQUAL_UINT16(1, workout_trace_write_csv(&trace, 0, text, 35));
    TEST_ASSERT_EQUAL_STRING("5,running,124,,0.00,,115,138,,,1,\n", text);
}

void test_csv_with_zero_size_leaves_buffer_alone(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    record_samples(1);

    uint16_t written = workout_trace_write_csv(&trace, 0, text, 0);

    TEST_ASSERT_EQUAL_UINT16(0, written);
    TEST_ASSERT_EQUAL_CHAR('x', text[0]);
}

void test_csv_past_last_row_is_empty(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    record_samples(1);

    uint16_t written = workout_trace_write_csv(&trace, 1, text, sizeof text);

    TEST_ASSERT_EQUAL_UINT16(0, written);
    TEST_ASSERT_EQUAL_STRING("", text);
}

void test_full_buffer_stops_recording(void)
{
    record_samples(1440);
    workout_trace_sample_t extra = sample_at(7205);

    bool recorded = workout_trace_record(&trace, &extra);

    TEST_ASSERT_FALSE(recorded);
    TEST_ASSERT_EQUAL_UINT16(1440, workout_trace_count(&trace));
}

void test_clear_empties(void)
{
    char text[CSV_TEXT_SIZE] = "x";
    record_samples(1);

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
    RUN_TEST(test_values_are_rounded_to_column_precision);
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

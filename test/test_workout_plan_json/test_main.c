#include <string.h>
#include <unity.h>
#include "workout_plan_json.h"

#define VALID_BODY "{\"steps\":[{\"hr_low\":117,\"hr_high\":137,\"duration_s\":60}]}"

static workout_plan_t s_plan;

void setUp(void)
{
    memset(&s_plan, 0, sizeof(s_plan));
}

void tearDown(void) {}

static bool parse(const char *body)
{
    return workout_plan_json_parse(body, strlen(body), &s_plan);
}

static void assert_step(int index, int hr_low, int hr_high, int duration_s)
{
    const workout_step_t *step = &s_plan.steps[index];
    TEST_ASSERT_EQUAL_INT(hr_low, step->hr_low);
    TEST_ASSERT_EQUAL_INT(hr_high, step->hr_high);
    TEST_ASSERT_EQUAL_INT(duration_s, step->duration_s);
    TEST_ASSERT_EQUAL_INT(0, step->repeat);
}

static void test_flat_steps_keep_order(void)
{
    TEST_ASSERT_TRUE(parse("{\"steps\":[{\"hr_low\":117,\"hr_high\":137,\"duration_s\":60},"
                           "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":60}]}"));

    TEST_ASSERT_EQUAL_INT(2, s_plan.step_count);
    assert_step(0, 117, 137, 60);
    assert_step(1, 138, 148, 60);
    TEST_ASSERT_EQUAL_INT(WORKOUT_JUMP_BOOST, s_plan.jump);
}

static void test_out_of_range_values_reach_plan(void)
{
    TEST_ASSERT_TRUE(parse("{\"steps\":[{\"hr_low\":-1,\"hr_high\":393,\"duration_s\":60}]}"));

    assert_step(0, -1, 393, 60);
}

static void test_malformed_body_is_rejected(void)
{
    static const char *const bodies[] = {
        "",
        "{\"steps\":[",
        VALID_BODY "x",
        "[]",
        "{}",
        "{\"steps\":[]}",
        "{\"steps\":[{\"hr_low\":120.5,\"hr_high\":137,\"duration_s\":60}]}",
        "{\"steps\":[{\"hr_low\":117,\"hr_high\":137,\"duration_s\":\"60\"}]}",
        "{\"steps\":[{\"hr_low\":117,\"duration_s\":60}]}",
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        TEST_ASSERT_FALSE_MESSAGE(parse(bodies[i]), bodies[i]);
    }

    static const char with_nul[] = VALID_BODY "\0 ";
    TEST_ASSERT_FALSE_MESSAGE(workout_plan_json_parse(with_nul, sizeof(with_nul) - 1, &s_plan),
                              "NUL in the middle");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_flat_steps_keep_order);
    RUN_TEST(test_out_of_range_values_reach_plan);
    RUN_TEST(test_malformed_body_is_rejected);
    return UNITY_END();
}

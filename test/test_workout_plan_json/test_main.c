// Parser of the workout plan body and writer of the plan response; setUp clears the plan, nothing else to clean up.
// Run: pio test -e native -f test_workout_plan_json
#include <string.h>
#include <unity.h>
#include "workout_plan_json.h"

#define STEP "{\"hr_low\":117,\"hr_high\":137,\"duration_s\":60}"
#define STEP_WITH(field) "{\"hr_low\":117,\"hr_high\":137,\"duration_s\":60," field "}"
#define VALID_BODY "{\"steps\":[" STEP "]}"
#define PLAN_OF(step) "{\"steps\":[" step "]}"
#define PLAN_WITH(field) "{" field ",\"steps\":[" STEP "]}"
#define GROUP(repeat) "{\"steps\":[{\"repeat\":" repeat ",\"steps\":[" STEP "]}]}"
#define TEN_LETTERS "aaaaaaaaaa"
#define SIXTY_TWO_LETTERS \
    TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS "aa"

// The example of README.md
#define EXAMPLE_BODY \
    "{\"jump\":\"boost\",\"steps\":[" \
    "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":420}," \
    "{\"repeat\":3,\"steps\":[" \
    "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480}," \
    "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":180}]}]}"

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

static void test_example_expands_to_seven_steps(void)
{
    static const int durations_s[] = { 420, 480, 180, 480, 180, 480, 180 };

    TEST_ASSERT_TRUE(parse(EXAMPLE_BODY));

    TEST_ASSERT_EQUAL_INT(7, s_plan.step_count);
    for (int i = 0; i < 7; i++) {
        TEST_ASSERT_EQUAL_INT(durations_s[i], s_plan.steps[i].duration_s);
    }
    TEST_ASSERT_EQUAL_INT(0, s_plan.steps[0].repeat);
    TEST_ASSERT_EQUAL_INT(0, s_plan.steps[0].repeat_count);
    TEST_ASSERT_EQUAL_INT(2, s_plan.steps[3].repeat);
    TEST_ASSERT_EQUAL_INT(3, s_plan.steps[3].repeat_count);
}

static void test_jump_modes(void)
{
    TEST_ASSERT_TRUE(parse(PLAN_WITH("\"jump\":\"direct\"")));
    TEST_ASSERT_EQUAL_INT(WORKOUT_JUMP_DIRECT, s_plan.jump);

    TEST_ASSERT_TRUE(parse(VALID_BODY));
    TEST_ASSERT_EQUAL_INT(WORKOUT_JUMP_BOOST, s_plan.jump);
}

static void test_unknown_fields_are_ignored(void)
{
    static const char *const bodies[] = {
        PLAN_WITH("\"x\":1.5"),
        "{\"steps\":[{\"x\":1.5,\"repeat\":2,\"steps\":[" STEP "]}]}",
        "{\"steps\":[{\"x\":1.5,\"hr_low\":117,\"hr_high\":137,\"duration_s\":60}]}",
        "{\"steps\":[{\"hr_low\":117,\"repeat\":2,\"steps\":[" STEP "]}]}",
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        TEST_ASSERT_TRUE_MESSAGE(parse(bodies[i]), bodies[i]);
    }
}

static void test_structure_errors_are_rejected(void)
{
    static const char *const bodies[] = {
        "{\"steps\":[{\"repeat\":2,\"steps\":[]}]}",
        // The inner group is also a complete step, so only its "repeat" makes it wrong
        "{\"steps\":[{\"repeat\":2,\"steps\":[{\"repeat\":2,\"hr_low\":117,\"hr_high\":137,"
        "\"duration_s\":60,\"steps\":[" STEP "]}]}]}",
        GROUP("0"),
        GROUP("65"),
        GROUP("1.5"),
        GROUP("null"),
        "{\"steps\":[{\"repeat\":64,\"steps\":[" STEP "]}," STEP "]}",
        PLAN_WITH("\"jump\":\"fast\""),
        PLAN_WITH("\"jump\":1"),
        PLAN_WITH("\"jump\":null"),
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        TEST_ASSERT_FALSE_MESSAGE(parse(bodies[i]), bodies[i]);
    }
}

static void test_64_steps_are_accepted(void)
{
    TEST_ASSERT_TRUE(parse(GROUP("64")));

    TEST_ASSERT_EQUAL_INT(64, s_plan.step_count);
}

// The main object is level 1, so 15 arrays reach level 16
static void test_deep_nesting_is_rejected(void)
{
    TEST_ASSERT_TRUE_MESSAGE(parse(PLAN_WITH("\"x\":[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]")), "level 16");
    TEST_ASSERT_FALSE_MESSAGE(parse(PLAN_WITH("\"x\":[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]")), "level 17");
    TEST_ASSERT_TRUE_MESSAGE(parse(PLAN_WITH("\"x\":\"[[[[[[[[[[[[[[[[[[[[\"")), "inside a string");
    TEST_ASSERT_TRUE_MESSAGE(parse(PLAN_WITH("\"x\":\"\\\"[[[[[[[[[[[[[[[[[[[[\"")),
                             "after an escaped quote");
}

static void test_name_reaches_plan(void)
{
    TEST_ASSERT_TRUE(parse(PLAN_WITH("\"name\":\"Próg 3×8\"")));

    TEST_ASSERT_EQUAL_STRING("Próg 3×8", s_plan.name);
}

static void test_missing_name_is_empty(void)
{
    TEST_ASSERT_TRUE(parse(VALID_BODY));

    TEST_ASSERT_EQUAL_STRING("", s_plan.name);
}

static void test_name_of_other_type_is_empty(void)
{
    TEST_ASSERT_TRUE(parse(PLAN_WITH("\"name\":5")));

    TEST_ASSERT_EQUAL_STRING("", s_plan.name);
}

// The name holds 63 bytes, so only the first of the 2 bytes of "ą" would fit after 62 letters
static void test_long_name_is_cut_at_character_boundary(void)
{
    TEST_ASSERT_TRUE(parse(PLAN_WITH("\"name\":\"" SIXTY_TWO_LETTERS "ąb\"")));

    TEST_ASSERT_EQUAL_STRING(SIXTY_TWO_LETTERS, s_plan.name);
}

static void test_step_kinds_reach_plan(void)
{
    static const struct {
        const char *body;
        workout_step_kind_t kind;
    } cases[] = {
        { PLAN_OF(STEP_WITH("\"kind\":\"warmup\"")), WORKOUT_STEP_WARMUP },
        { PLAN_OF(STEP_WITH("\"kind\":\"interval\"")), WORKOUT_STEP_INTERVAL },
        { PLAN_OF(STEP_WITH("\"kind\":\"recovery\"")), WORKOUT_STEP_RECOVERY },
        { PLAN_OF(STEP_WITH("\"kind\":\"rest\"")), WORKOUT_STEP_REST },
        { PLAN_OF(STEP_WITH("\"kind\":\"cooldown\"")), WORKOUT_STEP_COOLDOWN },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        TEST_ASSERT_TRUE_MESSAGE(parse(cases[i].body), cases[i].body);
        TEST_ASSERT_EQUAL_INT_MESSAGE(cases[i].kind, s_plan.steps[0].kind, cases[i].body);
    }
}

static void test_unknown_step_kind_is_none(void)
{
    static const char *const bodies[] = {
        PLAN_OF(STEP),
        PLAN_OF(STEP_WITH("\"kind\":\"sprint\"")),
        PLAN_OF(STEP_WITH("\"kind\":5")),
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        TEST_ASSERT_TRUE_MESSAGE(parse(bodies[i]), bodies[i]);
        TEST_ASSERT_EQUAL_INT(1, s_plan.step_count);
        TEST_ASSERT_EQUAL_INT_MESSAGE(WORKOUT_STEP_NONE, s_plan.steps[0].kind, bodies[i]);
    }
}

static void test_step_kind_is_kept_in_each_repetition(void)
{
    TEST_ASSERT_TRUE(parse("{\"steps\":[{\"repeat\":2,\"steps\":["
                           STEP_WITH("\"kind\":\"interval\"") "]}]}"));

    TEST_ASSERT_EQUAL_INT(2, s_plan.step_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STEP_INTERVAL, s_plan.steps[0].kind);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STEP_INTERVAL, s_plan.steps[1].kind);
}

static const workout_started_plan_t TWO_STEP_PLAN = {
    .plan = {
        .steps = {
            { .hr_low = 115, .hr_high = 138, .duration_s = 420 },
            { .hr_low = 138, .hr_high = 148, .duration_s = 480 },
        },
        .step_count = 2,
    },
    .usual_speeds_kmh = { 0.0f, 9.6f },
    .limits = { .speed_min_kmh = 1.6f, .speed_max_kmh = 11.0f },
};
static const char TWO_STEP_TEXT[] =
    "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":1.6,\"speed_max_kmh\":11.0,\"steps\":["
    "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":420,\"kind\":null,\"usual_speed_kmh\":null},"
    "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480,\"kind\":null,\"usual_speed_kmh\":9.6}]}";

static void test_plan_is_written_with_its_id(void)
{
    char text[sizeof(TWO_STEP_TEXT)];

    size_t length = workout_plan_json_write(&TWO_STEP_PLAN, 0xaa, text, sizeof(text));

    TEST_ASSERT_EQUAL_size_t(strlen(TWO_STEP_TEXT), length);
    TEST_ASSERT_EQUAL_STRING(TWO_STEP_TEXT, text);
}

static void test_plan_without_room_for_nul_is_not_written(void)
{
    char text[sizeof(TWO_STEP_TEXT) - 1];

    TEST_ASSERT_EQUAL_size_t(0, workout_plan_json_write(&TWO_STEP_PLAN, 0xaa, text, sizeof(text)));
}

static void test_step_kinds_are_written(void)
{
    static const workout_started_plan_t started = {
        .plan = {
            .steps = {
                { .hr_low = 138, .hr_high = 148, .duration_s = 480, .kind = WORKOUT_STEP_INTERVAL },
                { .hr_low = 115, .hr_high = 138, .duration_s = 180, .kind = WORKOUT_STEP_NONE },
                { .hr_low = 115, .hr_high = 138, .duration_s = 600, .kind = 255 },
            },
            .step_count = 3,
        },
        .limits = { .speed_min_kmh = 1.6f, .speed_max_kmh = 11.0f },
    };
    char text[512];

    TEST_ASSERT_GREATER_THAN(0, workout_plan_json_write(&started, 0xaa, text, sizeof(text)));

    TEST_ASSERT_EQUAL_STRING(
        "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":1.6,\"speed_max_kmh\":11.0,\"steps\":["
        "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480,\"kind\":\"interval\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":180,\"kind\":null,\"usual_speed_kmh\":null},"
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":600,\"kind\":null,\"usual_speed_kmh\":null}]}",
        text);
}

// 6145 B is the buffer of the web server: a body of 6144 B and the NUL
static void test_64_steps_with_kinds_fit_in_response(void)
{
    static char text[6145];
    workout_started_plan_t started = {
        .plan = { .step_count = 64 },
        .limits = { .speed_min_kmh = 1.6f, .speed_max_kmh = 11.0f },
    };
    for (int i = 0; i < 64; i++) {
        started.plan.steps[i] = (workout_step_t){
            .hr_low = 138, .hr_high = 148, .duration_s = 1800, .kind = WORKOUT_STEP_RECOVERY,
        };
        started.usual_speeds_kmh[i] = 11.0f;
    }

    size_t length = workout_plan_json_write(&started, 0xaa, text, sizeof(text));

    // 64 steps of 87 B, 63 commas, 75 B before the steps and 2 B after them
    TEST_ASSERT_EQUAL_size_t(5708, length);
    TEST_ASSERT_EQUAL_size_t(5708, strlen(text));
}

static void test_limits_are_written_with_one_decimal(void)
{
    static const workout_started_plan_t started = {
        .plan = { .steps = { { .hr_low = 115, .hr_high = 138, .duration_s = 420 } }, .step_count = 1 },
        .limits = { .speed_min_kmh = 2.0f, .speed_max_kmh = 2.04f },
    };
    char text[256];

    TEST_ASSERT_GREATER_THAN(0, workout_plan_json_write(&started, 0xaa, text, sizeof(text)));

    TEST_ASSERT_EQUAL_STRING(
        "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":2.0,\"speed_max_kmh\":2.0,\"steps\":["
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":420,\"kind\":null,\"usual_speed_kmh\":null}]}",
        text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_flat_steps_keep_order);
    RUN_TEST(test_out_of_range_values_reach_plan);
    RUN_TEST(test_malformed_body_is_rejected);
    RUN_TEST(test_example_expands_to_seven_steps);
    RUN_TEST(test_jump_modes);
    RUN_TEST(test_unknown_fields_are_ignored);
    RUN_TEST(test_structure_errors_are_rejected);
    RUN_TEST(test_64_steps_are_accepted);
    RUN_TEST(test_deep_nesting_is_rejected);
    RUN_TEST(test_name_reaches_plan);
    RUN_TEST(test_missing_name_is_empty);
    RUN_TEST(test_name_of_other_type_is_empty);
    RUN_TEST(test_long_name_is_cut_at_character_boundary);
    RUN_TEST(test_step_kinds_reach_plan);
    RUN_TEST(test_unknown_step_kind_is_none);
    RUN_TEST(test_step_kind_is_kept_in_each_repetition);
    RUN_TEST(test_plan_is_written_with_its_id);
    RUN_TEST(test_plan_without_room_for_nul_is_not_written);
    RUN_TEST(test_step_kinds_are_written);
    RUN_TEST(test_64_steps_with_kinds_fit_in_response);
    RUN_TEST(test_limits_are_written_with_one_decimal);
    return UNITY_END();
}

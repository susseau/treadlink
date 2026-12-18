#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory
#include "../../components/ble_ftms_client/ftms_state.c"

static int s_calls;
static ftms_state_t s_reported_state;
static ftms_state_t s_state_seen_in_callback;

static void record_state_change(ftms_state_t state)
{
    s_calls++;
    s_reported_state = state;
    s_state_seen_in_callback = ftms_client_get_state();
}

void setUp(void)
{
    ftms_client_set_state_cb(NULL);
    ftms_client_set_state(FTMS_STATE_IDLE);
    s_calls = 0;
}

void tearDown(void)
{
}

void test_reports_new_state_on_change(void)
{
    ftms_client_set_state_cb(record_state_change);

    ftms_client_set_state(FTMS_STATE_SCANNING);

    TEST_ASSERT_EQUAL_INT(1, s_calls);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, s_reported_state);
}

void test_silent_on_same_state(void)
{
    ftms_client_set_state_cb(record_state_change);

    ftms_client_set_state(FTMS_STATE_IDLE);

    TEST_ASSERT_EQUAL_INT(0, s_calls);
}

void test_state_visible_inside_callback(void)
{
    ftms_client_set_state_cb(record_state_change);

    ftms_client_set_state(FTMS_STATE_CONNECTING);

    TEST_ASSERT_EQUAL_INT(1, s_calls);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_CONNECTING, s_state_seen_in_callback);
}

void test_no_callback_is_safe(void)
{
    ftms_client_set_state(FTMS_STATE_CONNECTING);

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_CONNECTING, ftms_client_get_state());
}

void test_connected_states(void)
{
    const ftms_state_t connected[] = {
        FTMS_STATE_DISCOVERING, FTMS_STATE_SUBSCRIBING, FTMS_STATE_STREAMING,
    };
    const ftms_state_t not_connected[] = {
        FTMS_STATE_IDLE, FTMS_STATE_SCANNING, FTMS_STATE_CONNECTING, FTMS_STATE_RECONNECTING,
    };

    for (unsigned i = 0; i < sizeof(connected) / sizeof(connected[0]); i++) {
        ftms_client_set_state(connected[i]);
        TEST_ASSERT_TRUE_MESSAGE(ftms_client_is_connected(), "expected connected");
    }
    for (unsigned i = 0; i < sizeof(not_connected) / sizeof(not_connected[0]); i++) {
        ftms_client_set_state(not_connected[i]);
        TEST_ASSERT_FALSE_MESSAGE(ftms_client_is_connected(), "expected not connected");
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_reports_new_state_on_change);
    RUN_TEST(test_silent_on_same_state);
    RUN_TEST(test_state_visible_inside_callback);
    RUN_TEST(test_no_callback_is_safe);
    RUN_TEST(test_connected_states);
    return UNITY_END();
}

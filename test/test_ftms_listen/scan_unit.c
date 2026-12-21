// ftms_scan.c is built as its own unit: it names its log tag TAG like ftms_state.c, and its GAP
// callback leaves a parameter unused as ESP-IDF builds allow
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "../../components/ble_ftms_client/ftms_scan.c"

// GAP call log of test_main.c
void record_gap_call(const char *name);

static int s_disc_calls;
static int s_disc_rc;

int ble_gap_disc(uint8_t own_addr_type, int32_t duration_ms,
                 const struct ble_gap_disc_params *disc_params, ble_gap_event_fn *cb, void *cb_arg)
{
    record_gap_call("ble_gap_disc");
    s_disc_calls++;
    return s_disc_rc;
}

// No test delivers an advertisement, so none is ever parsed
int ble_hs_adv_parse_fields(struct ble_hs_adv_fields *adv_fields, const uint8_t *src, uint8_t src_len)
{
    return BLE_HS_EAPP;
}

uint16_t ble_uuid_u16(const ble_uuid_t *uuid)
{
    return 0;
}

void scan_unit_reset(void)
{
    s_disc_calls = 0;
    s_disc_rc = 0;
    s_scan_count = 0;
}

void scan_unit_set_disc_rc(int rc)
{
    s_disc_rc = rc;
}

int scan_unit_disc_calls(void)
{
    return s_disc_calls;
}

// One result left by an earlier scan
void scan_unit_seed_result(void)
{
    memset(&s_scan_results[0], 0, sizeof(s_scan_results[0]));
    s_scan_results[0].addr[0] = 0x11;
    s_scan_count = 1;
}

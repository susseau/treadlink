#include "config_model.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define DEFAULT_CADENCE_FACTOR 1.8f
#define DEFAULT_CADENCE_OFFSET 136.0f
#define DEFAULT_SPEED_MAX_KMH 11.0f
#define DEFAULT_SPEED_MIN_KMH 1.6f
#define DEFAULT_HR_MAX_BPM 175
#define SPEED_EQUAL_TOLERANCE_KMH 0.05f
#define MAX_CADENCE_FACTOR 10.0f
#define MAX_CADENCE_OFFSET 250.0f

// Size of the blob stored in NVS by firmware before tl-z8m.1 (same on xtensa and x86-64)
_Static_assert(sizeof(treadlink_config_v1_t) == 160, "v1 config layout must not change");
// The v1 fields are a prefix of the current layout, so a v1 blob is copied in one piece
_Static_assert(offsetof(treadlink_config_t, wifi_pass) == offsetof(treadlink_config_v1_t, wifi_pass),
               "current config must start with the v1 fields");
_Static_assert(offsetof(treadlink_config_t, speed_max_kmh) >= sizeof(treadlink_config_v1_t),
               "limits must lie behind the v1 fields");

static bool cadence_factor_in_range(float cadence_factor);
static bool cadence_offset_in_range(float cadence_offset);
static bool is_printable_without_spaces(const char *text);
static bool has_text_after_prefix(const char *text, const char *prefix);

void config_model_defaults(treadlink_config_t *config)
{
    memset(config, 0, sizeof(*config));
    config->auto_connect = true;
    config->cadence_factor = DEFAULT_CADENCE_FACTOR;
    config->cadence_offset = DEFAULT_CADENCE_OFFSET;
    config->wifi_mode = 0; // AP
    config->speed_max_kmh = DEFAULT_SPEED_MAX_KMH;
    config->speed_min_kmh = DEFAULT_SPEED_MIN_KMH;
    config->hr_max_bpm = DEFAULT_HR_MAX_BPM;
}

bool config_model_from_blob(const void *blob, size_t blob_len, treadlink_config_t *config)
{
    config_model_defaults(config);
    if (blob_len != sizeof(treadlink_config_v1_t) && blob_len < sizeof(treadlink_config_t)) {
        return false;
    }

    size_t known_len = blob_len < sizeof(treadlink_config_t) ? blob_len : sizeof(treadlink_config_t);
    memcpy(config, blob, known_len);
    config_model_sanitize(config);
    return true;
}

void config_model_sanitize(treadlink_config_t *config)
{
    if (!cadence_factor_in_range(config->cadence_factor))
        config->cadence_factor = DEFAULT_CADENCE_FACTOR;
    if (!cadence_offset_in_range(config->cadence_offset))
        config->cadence_offset = DEFAULT_CADENCE_OFFSET;

    if (!config_model_limits_valid(config->speed_max_kmh, config->speed_min_kmh, config->hr_max_bpm)) {
        config->speed_max_kmh = DEFAULT_SPEED_MAX_KMH;
        config->speed_min_kmh = DEFAULT_SPEED_MIN_KMH;
        config->hr_max_bpm = DEFAULT_HR_MAX_BPM;
    }
    // Older firmware saved any posted number; the device already starts STA for every non-zero mode
    if (config->wifi_mode > 1)
        config->wifi_mode = 1;
}

static bool cadence_factor_in_range(float cadence_factor)
{
    return isfinite(cadence_factor) && cadence_factor >= 0.0f && cadence_factor <= MAX_CADENCE_FACTOR;
}

static bool cadence_offset_in_range(float cadence_offset)
{
    return isfinite(cadence_offset) && cadence_offset >= 0.0f && cadence_offset <= MAX_CADENCE_OFFSET;
}

bool config_model_settings_valid(float cadence_factor, float cadence_offset, int wifi_mode)
{
    bool wifi_mode_known = wifi_mode == 0 || wifi_mode == 1;
    return cadence_factor_in_range(cadence_factor) && cadence_offset_in_range(cadence_offset) && wifi_mode_known;
}

// Comparisons are written so that NaN fails every range check
bool config_model_limits_valid(float speed_max_kmh, float speed_min_kmh, int hr_max_bpm)
{
    bool speed_max_in_range = speed_max_kmh >= 2.0f && speed_max_kmh <= 16.0f;
    bool speed_min_in_range = speed_min_kmh >= 1.6f && speed_min_kmh <= 8.0f;
    bool hr_max_in_range = hr_max_bpm >= 120 && hr_max_bpm <= 220;
    return speed_max_in_range && speed_min_in_range && hr_max_in_range && speed_min_kmh < speed_max_kmh;
}

bool config_model_limits_equal(const treadlink_config_t *a, const treadlink_config_t *b)
{
    return fabsf(a->speed_max_kmh - b->speed_max_kmh) <= SPEED_EQUAL_TOLERANCE_KMH
        && fabsf(a->speed_min_kmh - b->speed_min_kmh) <= SPEED_EQUAL_TOLERANCE_KMH
        && a->hr_max_bpm == b->hr_max_bpm;
}

bool config_model_ota_token_valid(const char *token)
{
    size_t len = strlen(token);
    return len >= OTA_TOKEN_MIN_LEN && len <= OTA_TOKEN_MAX_LEN && is_printable_without_spaces(token);
}

static bool is_printable_without_spaces(const char *text)
{
    for (const char *c = text; *c != '\0'; c++) {
        if (*c < '!' || *c > '~') {
            return false;
        }
    }
    return true;
}

bool config_model_garmin_url_valid(const char *url)
{
    if (url[0] == '\0') {
        return true;
    }
    bool has_http_scheme = has_text_after_prefix(url, "http://") || has_text_after_prefix(url, "https://");
    bool has_query_or_fragment = strpbrk(url, "?#") != NULL;
    return has_http_scheme && !has_query_or_fragment && strlen(url) <= GARMIN_URL_MAX_LEN
        && is_printable_without_spaces(url);
}

static bool has_text_after_prefix(const char *text, const char *prefix)
{
    size_t prefix_len = strlen(prefix);
    return strncmp(text, prefix, prefix_len) == 0 && text[prefix_len] != '\0';
}

bool config_model_ota_token_matches(const char *stored, const char *given)
{
    size_t stored_len = strlen(stored);
    size_t given_len = strlen(given);
    if (stored_len == 0) {
        return false;
    }
    // Every stored byte is compared, so the time does not reveal the matching prefix
    unsigned diff = stored_len != given_len;
    for (size_t i = 0; i < stored_len; i++) {
        unsigned char given_byte = i < given_len ? (unsigned char)given[i] : 0;
        diff |= (unsigned char)stored[i] ^ given_byte;
    }
    return diff == 0;
}

config_model_ota_token_change_t config_model_ota_token_change(const char *stored, const char *current,
                                                              const char *posted, bool disable)
{
    if (!disable && posted[0] == '\0') {
        return OTA_TOKEN_KEEP;
    }
    // Without this anyone on the network could swap the token and then upload firmware
    if (stored[0] != '\0' && !config_model_ota_token_matches(stored, current)) {
        return OTA_TOKEN_UNAUTHORIZED;
    }
    if (disable) {
        return OTA_TOKEN_CLEAR;
    }
    return config_model_ota_token_valid(posted) ? OTA_TOKEN_SET : OTA_TOKEN_INVALID;
}

static int hex_digit_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// Hand-written instead of sscanf: "%02X" accepts single digits, signs and leading spaces,
// and sscanf ignores whatever follows the last byte.
bool config_model_parse_mac(const char *text, uint8_t addr[6])
{
    if (strlen(text) != CONFIG_MAC_TEXT_SIZE - 1) return false;

    uint8_t parsed[6];
    for (int i = 0; i < 6; i++) {
        const char *byte_text = text + i * 3;
        int high = hex_digit_value(byte_text[0]);
        int low = hex_digit_value(byte_text[1]);
        bool separator_ok = i == 5 || byte_text[2] == ':';
        if (high < 0 || low < 0 || !separator_ok) return false;
        parsed[i] = (uint8_t)(high << 4 | low);
    }
    // Text is most significant byte first, NimBLE addresses are little-endian
    for (int i = 0; i < 6; i++) {
        addr[i] = parsed[5 - i];
    }
    return true;
}

void config_model_format_mac(const uint8_t addr[6], char text[CONFIG_MAC_TEXT_SIZE])
{
    snprintf(text, CONFIG_MAC_TEXT_SIZE, "%02X:%02X:%02X:%02X:%02X:%02X",
             addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
}

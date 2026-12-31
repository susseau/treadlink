#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char treadmill_addr[18];    // "AA:BB:CC:DD:EE:FF"
    uint8_t treadmill_addr_type;
    char treadmill_name[32];
    bool auto_connect;
    float cadence_factor;       // speed-to-cadence multiplier
    float cadence_offset;       // cadence base offset
    bool speed_is_mph;          // treadmill reports mph instead of km/h
    uint8_t wifi_mode;          // 0=AP, 1=STA
    char wifi_ssid[33];
    char wifi_pass[65];
} treadlink_config_v1_t;   // layout written by firmware before tl-z8m.1; never change

typedef struct {
    char treadmill_addr[18];    // "AA:BB:CC:DD:EE:FF"
    uint8_t treadmill_addr_type;
    char treadmill_name[32];
    bool auto_connect;
    float cadence_factor;       // speed-to-cadence multiplier
    float cadence_offset;       // cadence base offset
    bool speed_is_mph;          // treadmill reports mph instead of km/h
    uint8_t wifi_mode;          // 0=AP, 1=STA
    char wifi_ssid[33];
    char wifi_pass[65];
    float speed_max_kmh;   // default 11.0, range 2.0-16.0
    float speed_min_kmh;   // default 1.6, range 1.6-8.0, below speed_max_kmh
    uint8_t hr_max_bpm;    // default 175, range 120-220
} treadlink_config_t;

void config_model_defaults(treadlink_config_t *config);
// Accepts the v1 layout and any blob at least as long as the current one: newer firmware adds
// fields only at the end of the layout, so its blob starts with the fields known here.
// false: unknown blob size, *config gets defaults
bool config_model_from_blob(const void *blob, size_t blob_len, treadlink_config_t *config);
// Out-of-range cadence values and invalid limits fall back to their defaults; an unknown wifi_mode becomes 1 (STA)
void config_model_sanitize(treadlink_config_t *config);
bool config_model_limits_valid(float speed_max_kmh, float speed_min_kmh, int hr_max_bpm);
// cadence_factor 0-10, cadence_offset 0-250 (NaN rejected), wifi_mode 0 (AP) or 1 (STA)
bool config_model_settings_valid(float cadence_factor, float cadence_offset, int wifi_mode);
// limits equal within 0.05 km/h and exactly for hr_max_bpm
bool config_model_limits_equal(const treadlink_config_t *a, const treadlink_config_t *b);

#define OTA_TOKEN_MIN_LEN 8
#define OTA_TOKEN_MAX_LEN 64

// 8-64 printable ASCII characters without spaces (safe in an HTTP header)
bool config_model_ota_token_valid(const char *token);
// Constant time for a given stored token; an empty stored token (OTA disabled) never matches
bool config_model_ota_token_matches(const char *stored, const char *given);

typedef enum {
    OTA_TOKEN_KEEP,          // nothing posted: the stored token stays
    OTA_TOKEN_SET,
    OTA_TOKEN_CLEAR,         // OTA turned off
    OTA_TOKEN_INVALID,       // the posted token breaks the format rule
    OTA_TOKEN_UNAUTHORIZED,  // a stored token changed without the current one
} config_model_ota_token_change_t;

// stored: token kept on the device ("" = none); current: the token proving the right to change it;
// posted: the new token ("" = none); disable: request to turn OTA off
config_model_ota_token_change_t config_model_ota_token_change(const char *stored, const char *current,
                                                              const char *posted, bool disable);

#define GARMIN_URL_MAX_LEN 128

// "" (no address) or http:// or https:// with at least one character after it: up to
// GARMIN_URL_MAX_LEN printable ASCII characters without spaces, '?' and '#', because the pages
// append the path of the workout. The panel checks the host and the port.
bool config_model_garmin_url_valid(const char *url);

#define CONFIG_MAC_TEXT_SIZE 18

// "AA:BB:CC:DD:EE:FF" -> addr in NimBLE order (addr[0] = last byte).
// false unless text is exactly six 2-digit hex fields separated by ':', nothing more
bool config_model_parse_mac(const char *text, uint8_t addr[6]);
// addr in NimBLE order -> "AA:BB:CC:DD:EE:FF"
void config_model_format_mac(const uint8_t addr[6], char text[CONFIG_MAC_TEXT_SIZE]);

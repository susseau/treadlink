#include "telemetry_service.h"
#include "event_log.h"
#include "settings.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex;
static treadmill_telemetry_t s_telemetry;
// Copy of the config field: treadmill_telemetry_t fields are private to its module
static bool s_speed_is_mph;

void telemetry_service_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    configASSERT(s_mutex != NULL);
    treadlink_config_t config = settings_get();
    telemetry_config_t telemetry_config = telemetry_config_from(&config);
    telemetry_init(&s_telemetry, &telemetry_config);
    s_speed_is_mph = telemetry_config.speed_is_mph;
    ESP_ERROR_CHECK(settings_on_change(telemetry_service_set_config));
}

void telemetry_service_set_config(const treadlink_config_t *config)
{
    telemetry_config_t telemetry_config = telemetry_config_from(config);
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    telemetry_set_config(&s_telemetry, &telemetry_config);
    s_speed_is_mph = telemetry_config.speed_is_mph;
    xSemaphoreGive(s_mutex);
}

telemetry_sample_t telemetry_service_on_ftms(const ftms_treadmill_data_t *ftms)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    telemetry_sample_t sample = telemetry_update(&s_telemetry, ftms, event_log_now_ms());
    xSemaphoreGive(s_mutex);
    return sample;
}

telemetry_sample_t telemetry_service_on_simulation(const ftms_treadmill_data_t *ftms)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    telemetry_sample_t sample = telemetry_simulate(&s_telemetry, ftms, event_log_now_ms());
    xSemaphoreGive(s_mutex);
    return sample;
}

telemetry_sample_t telemetry_service_last_sample(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    telemetry_sample_t sample = telemetry_last_sample(&s_telemetry);
    xSemaphoreGive(s_mutex);
    return sample;
}

void telemetry_service_forget_sample(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    telemetry_forget_sample(&s_telemetry);
    xSemaphoreGive(s_mutex);
}

void telemetry_service_reset_distance(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    telemetry_reset_distance(&s_telemetry);
    xSemaphoreGive(s_mutex);
}

uint16_t telemetry_service_to_treadmill_units(float speed_kmh)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint16_t units = telemetry_kmh_to_treadmill_units(speed_kmh, s_speed_is_mph);
    xSemaphoreGive(s_mutex);
    return units;
}

bool telemetry_service_is_mph(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool is_mph = s_speed_is_mph;
    xSemaphoreGive(s_mutex);
    return is_mph;
}

#include "wifi_manager.h"
#include "esp_check.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "event_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdns.h"
#include "sdkconfig.h"
#include "wifi_policy.h"
#include <string.h>

static const char *TAG = "wifi_mgr";

// web_server starts httpd with HTTPD_DEFAULT_CONFIG(), i.e. on port 80
static const uint16_t PANEL_HTTP_PORT = 80;

// esp_netif rejects longer names (ESP_NETIF_HOSTNAME_MAX_SIZE in
// esp_netif_lwip.c), and the STA path would then abort on every boot
_Static_assert(sizeof(CONFIG_TREADLINK_HOSTNAME) > 1 &&
                   sizeof(CONFIG_TREADLINK_HOSTNAME) <= 32 + 1,
               "CONFIG_TREADLINK_HOSTNAME must be 1-32 characters");

static esp_netif_t *s_netif_ap;
static esp_netif_t *s_netif_sta;
static bool s_ap_mode;  // the AP is the only interface, by choice or after a failed STA start

#define NOTIFY_LOST_IP (1u << 0)
#define NOTIFY_GOT_IP (1u << 1)
#define STA_TASK_PERIOD_MS 1000

// Owned by sta_task: the only place that calls esp_wifi after startup,
// so events never race with a mode change or a connect
typedef struct {
    wifi_policy_t policy;
    uint32_t next_attempt_ms;
    // From an accepted esp_wifi_connect until the next STA_DISCONNECTED,
    // so it also covers the time STA holds an IP
    bool attempt_running;
} sta_link_t;

static TaskHandle_t s_sta_task_handle;
static char s_sta_ssid[33];
// Copies for readers in other tasks; written by sta_task
// (s_ap_fallback also once at startup, before any reader, when STA fails to start)
static volatile bool s_sta_connected;
static volatile bool s_ap_fallback;
// Owned by sta_task: APSTA is on but the AP config failed, so the AP may run
// open under the default ESP name until the switch back to STA succeeds
static bool s_ap_rollback_pending;

static void notify_sta_task(uint32_t notification)
{
    // No task in AP mode
    if (s_sta_task_handle != NULL) {
        xTaskNotify(s_sta_task_handle, notification, eSetBits);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_AP_STACONNECTED: {
            wifi_event_ap_staconnected_t *evt = event_data;
            ESP_LOGI(TAG, "Station connected (AID=%d)", evt->aid);
            break;
        }
        case WIFI_EVENT_AP_STADISCONNECTED: {
            wifi_event_ap_stadisconnected_t *evt = event_data;
            ESP_LOGI(TAG, "Station disconnected (AID=%d)", evt->aid);
            break;
        }
        case WIFI_EVENT_STA_DISCONNECTED:
            ESP_LOGW(TAG, "STA disconnected");
            notify_sta_task(NOTIFY_LOST_IP);
            break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *evt = event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&evt->ip_info.ip));
        notify_sta_task(NOTIFY_GOT_IP);
    }
}

// Announces <hostname>.local with the panel service.
// mDNS follows the AP and STA netifs by itself.
static esp_err_t start_mdns(void)
{
    const char *host = CONFIG_TREADLINK_HOSTNAME;

    ESP_RETURN_ON_ERROR(mdns_init(), TAG, "mDNS init failed");
    ESP_RETURN_ON_ERROR(mdns_hostname_set(host), TAG,
                        "mDNS hostname failed");
    ESP_RETURN_ON_ERROR(mdns_instance_name_set("TreadLink"), TAG,
                        "mDNS instance name failed");
    ESP_RETURN_ON_ERROR(mdns_service_add(NULL, "_http", "_tcp",
                                         PANEL_HTTP_PORT, NULL, 0),
                        TAG, "mDNS service failed");
    ESP_LOGI(TAG, "mDNS: %s.local", host);
    return ESP_OK;
}

static esp_err_t init_network(void)
{
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif init failed");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG,
                        "event loop failed");

    s_netif_ap = esp_netif_create_default_wifi_ap();
    s_netif_sta = esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&cfg), TAG, "WiFi init failed");

    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                             wifi_event_handler, NULL, NULL),
                        TAG, "WiFi event handler failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                             wifi_event_handler, NULL, NULL),
                        TAG, "IP event handler failed");

    // The panel stays reachable by IP, so a mDNS failure is not fatal
    if (start_mdns() != ESP_OK) {
        ESP_LOGW(TAG, "Continuing without mDNS");
    }

    ESP_LOGI(TAG, "WiFi manager initialized");
    return ESP_OK;
}

static wifi_config_t build_ap_config(void)
{
    return (wifi_config_t){
        .ap = {
            .ssid = "TreadLink",
            .ssid_len = 9,
            .password = "treadlink",
            .channel = 6,
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .required = false,
            },
        },
    };
}

static esp_err_t start_ap(void)
{
    wifi_config_t wifi_config = build_ap_config();

    // best-effort, may fail on AP
    esp_netif_set_hostname(s_netif_ap, CONFIG_TREADLINK_HOSTNAME);
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_AP), TAG, "AP mode failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &wifi_config), TAG,
                        "AP config failed");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "AP start failed");

    s_ap_mode = true;
    ESP_LOGI(TAG, "AP started: SSID=TreadLink, IP=192.168.4.1");
    return ESP_OK;
}

static esp_err_t start_sta(const char *ssid, const char *pass)
{
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, pass, sizeof(wifi_config.sta.password) - 1);

    ESP_RETURN_ON_ERROR(esp_netif_set_hostname(s_netif_sta, CONFIG_TREADLINK_HOSTNAME),
                        TAG, "STA hostname failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "STA mode failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &wifi_config), TAG,
                        "STA config failed");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "STA start failed");

    ESP_LOGI(TAG, "STA started for: %s", ssid);
    return ESP_OK;
}

static void roll_back_unconfigured_ap(void)
{
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    s_ap_rollback_pending = (err != ESP_OK);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Fallback AP rollback failed: %s, retrying", esp_err_to_name(err));
    }
}

static void start_fallback_ap(void)
{
    wifi_config_t wifi_config = build_ap_config();

    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Fallback AP mode failed: %s, retrying", esp_err_to_name(err));
        return;
    }
    err = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Fallback AP config failed: %s, retrying", esp_err_to_name(err));
        roll_back_unconfigured_ap();
        return;
    }

    s_ap_fallback = true;
    ESP_LOGW(TAG, "Fallback AP started: SSID=TreadLink, IP=192.168.4.1");
    event_log('W', "No IP from %s for 30 s, AP TreadLink on", s_sta_ssid);
}

static void stop_fallback_ap(void)
{
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Fallback AP stop failed: %s, retrying", esp_err_to_name(err));
        return;
    }

    s_ap_fallback = false;
    ESP_LOGI(TAG, "Fallback AP stopped");
    event_log('I', "Connected to %s, AP TreadLink off", s_sta_ssid);
}

static esp_err_t connect_sta(void)
{
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "STA connect failed: %s, retrying", esp_err_to_name(err));
    }
    return err;
}

static void apply_ip_events(sta_link_t *link, uint32_t events, uint32_t now_ms)
{
    // GOT_IP first: when both arrive in one pass the IP came before the
    // disconnect, because only this task starts the next attempt
    if (events & NOTIFY_GOT_IP) {
        s_sta_connected = true;
        wifi_policy_got_ip(&link->policy);
    }
    if (events & NOTIFY_LOST_IP) {
        s_sta_connected = false;
        wifi_policy_lost_ip(&link->policy, now_ms);
        link->attempt_running = false;
        link->next_attempt_ms = now_ms + wifi_policy_retry_delay_ms(&link->policy);
    }
}

static void switch_fallback_ap_when_due(sta_link_t *link, uint32_t now_ms)
{
    // The policy reports START_AP and STOP_AP only once, so a failed switch
    // is retried from the policy state on every pass
    wifi_policy_tick(&link->policy, now_ms);
    if (s_ap_rollback_pending) {
        roll_back_unconfigured_ap();
        return;
    }
    bool ap_wanted = wifi_policy_ap_fallback(&link->policy);
    if (ap_wanted && !s_ap_fallback) {
        start_fallback_ap();
    } else if (!ap_wanted && s_ap_fallback) {
        stop_fallback_ap();
    }
}

static void connect_sta_when_due(sta_link_t *link, uint32_t now_ms)
{
    // Signed difference stays correct when the ms clock wraps
    bool attempt_due = (int32_t)(now_ms - link->next_attempt_ms) >= 0;
    if (link->attempt_running || !attempt_due) {
        return;
    }
    if (connect_sta() == ESP_OK) {
        link->attempt_running = true;
    }
}

static void sta_task(void *arg)
{
    sta_link_t link = {.next_attempt_ms = event_log_now_ms()};
    uint32_t events = 0;

    wifi_policy_start(&link.policy, link.next_attempt_ms);
    while (1) {
        uint32_t now_ms = event_log_now_ms();
        apply_ip_events(&link, events, now_ms);
        switch_fallback_ap_when_due(&link, now_ms);
        connect_sta_when_due(&link, now_ms);

        if (xTaskNotifyWait(0, UINT32_MAX, &events,
                            pdMS_TO_TICKS(STA_TASK_PERIOD_MS)) != pdTRUE) {
            events = 0;
        }
    }
}

static esp_err_t start_sta_task(void)
{
    if (xTaskCreate(sta_task, "wifi_mgr", 3072, NULL, 5, &s_sta_task_handle) != pdPASS) {
        ESP_LOGE(TAG, "WiFi task creation failed");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static esp_err_t start_sta_with_task(const treadlink_config_t *config)
{
    // Before start_sta, so the panel names the network also after a failed start
    strlcpy(s_sta_ssid, config->wifi_ssid, sizeof(s_sta_ssid));
    ESP_RETURN_ON_ERROR(start_sta(config->wifi_ssid, config->wifi_pass), TAG,
                        "STA start failed");
    return start_sta_task();
}

static esp_err_t start_ap_after_failed_sta(const char *ssid, esp_err_t sta_err)
{
    // Without the AP a device with a broken STA setup could only be fixed over USB
    ESP_LOGE(TAG, "STA start failed: %s, starting AP", esp_err_to_name(sta_err));
    event_log('W', "WiFi %s failed to start, AP TreadLink on", ssid);
    ESP_RETURN_ON_ERROR(start_ap(), TAG, "AP after failed STA start failed");
    s_ap_fallback = true;
    return ESP_OK;
}

esp_err_t wifi_manager_start(const treadlink_config_t *config)
{
    ESP_RETURN_ON_ERROR(init_network(), TAG, "Network init failed");
    if (config->wifi_mode == 0) {
        return start_ap();
    }

    esp_err_t err = start_sta_with_task(config);
    if (err != ESP_OK) {
        return start_ap_after_failed_sta(config->wifi_ssid, err);
    }
    return ESP_OK;
}

bool wifi_manager_network_ready(void)
{
    return s_ap_mode || s_sta_connected || s_ap_fallback;
}

bool wifi_manager_ap_fallback_active(void)
{
    return s_ap_fallback;
}

wifi_state_t wifi_manager_state(void)
{
    return wifi_state_select(s_ap_mode, s_ap_fallback, s_sta_connected);
}

const char *wifi_manager_sta_ssid(void)
{
    return s_sta_ssid;
}

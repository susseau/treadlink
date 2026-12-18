#include "wifi_manager.h"
#include "esp_check.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "event_log.h"
#include "mdns.h"
#include "sdkconfig.h"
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
static bool s_sta_connected;
static bool s_ap_mode;  // the AP actually started, by choice or as the STA fallback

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
            ESP_LOGW(TAG, "STA disconnected, reconnecting...");
            s_sta_connected = false;
            esp_wifi_connect();
            break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *evt = event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&evt->ip_info.ip));
        s_sta_connected = true;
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

static esp_err_t start_ap(void)
{
    wifi_config_t wifi_config = {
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
    ESP_RETURN_ON_ERROR(esp_wifi_connect(), TAG, "STA connect failed");

    ESP_LOGI(TAG, "STA connecting to: %s", ssid);
    return ESP_OK;
}

esp_err_t wifi_manager_start(const treadlink_config_t *config)
{
    esp_err_t err = init_network();
    if (err != ESP_OK) {
        return err;
    }
    if (config->wifi_mode == 0) {
        return start_ap();
    }

    err = start_sta(config->wifi_ssid, config->wifi_pass);
    if (err == ESP_OK) {
        return ESP_OK;
    }
    // Without the AP a device with a broken STA setup could only be fixed over USB
    ESP_LOGE(TAG, "STA start failed: %s, starting AP", esp_err_to_name(err));
    event_log('W', "WiFi %s failed to start, AP TreadLink on", config->wifi_ssid);
    return start_ap();
}

bool wifi_manager_network_ready(void)
{
    return s_ap_mode || s_sta_connected;
}

#include "pwa_assets.h"
#include "http_routes.h"
#include "esp_log.h"
#include <stdint.h>

static const char *TAG = "pwa_assets";

extern const uint8_t manifest_start[] asm("_binary_manifest_webmanifest_start");
extern const uint8_t manifest_end[] asm("_binary_manifest_webmanifest_end");
extern const uint8_t icon_192_start[] asm("_binary_icon_192_png_start");
extern const uint8_t icon_192_end[] asm("_binary_icon_192_png_end");
extern const uint8_t icon_512_start[] asm("_binary_icon_512_png_start");
extern const uint8_t icon_512_end[] asm("_binary_icon_512_png_end");

typedef struct {
    const uint8_t *start;
    const uint8_t *end;
    const char *content_type;
} pwa_asset_t;

static const pwa_asset_t s_manifest = {manifest_start, manifest_end, "application/manifest+json"};
static const pwa_asset_t s_icon_192 = {icon_192_start, icon_192_end, "image/png"};
static const pwa_asset_t s_icon_512 = {icon_512_start, icon_512_end, "image/png"};

static esp_err_t handler_asset(httpd_req_t *req)
{
    const pwa_asset_t *asset = req->user_ctx;
    esp_err_t err = httpd_resp_set_type(req, asset->content_type);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s: setting Content-Type failed: %s", req->uri, esp_err_to_name(err));
        return err;
    }
    // The files change only with a firmware update, so a day of caching costs nothing
    err = httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s: setting Cache-Control failed: %s", req->uri, esp_err_to_name(err));
        return err;
    }
    return httpd_resp_send(req, (const char *)asset->start, asset->end - asset->start);
}

static const httpd_uri_t uri_manifest = {
    .uri = "/manifest.webmanifest", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_manifest
};
static const httpd_uri_t uri_icon_192 = {
    .uri = "/icon-192.png", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_icon_192
};
static const httpd_uri_t uri_icon_512 = {
    .uri = "/icon-512.png", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_icon_512
};

esp_err_t pwa_assets_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {&uri_manifest, &uri_icon_192, &uri_icon_512};
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}

#include "pwa_assets.h"
#include "http_routes.h"
#include "esp_log.h"
#include <stdint.h>

static const char *TAG = "pwa_assets";

extern const uint8_t index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_gz_end[] asm("_binary_index_html_gz_end");
extern const uint8_t manifest_start[] asm("_binary_manifest_webmanifest_start");
extern const uint8_t manifest_end[] asm("_binary_manifest_webmanifest_end");
extern const uint8_t icon_192_start[] asm("_binary_icon_192_png_start");
extern const uint8_t icon_192_end[] asm("_binary_icon_192_png_end");
extern const uint8_t icon_512_start[] asm("_binary_icon_512_png_start");
extern const uint8_t icon_512_end[] asm("_binary_icon_512_png_end");
extern const uint8_t favicon_svg_start[] asm("_binary_favicon_svg_start");
extern const uint8_t favicon_svg_end[] asm("_binary_favicon_svg_end");
extern const uint8_t favicon_ico_start[] asm("_binary_favicon_ico_start");
extern const uint8_t favicon_ico_end[] asm("_binary_favicon_ico_end");

typedef struct {
    const uint8_t *start;
    const uint8_t *end;
    const char *content_type;
    const char *cache_control;
    const char *content_encoding; // NULL: sent as is
} pwa_asset_t;

// The panel must load the page of newly flashed firmware at once
static const pwa_asset_t s_index = {index_html_gz_start, index_html_gz_end, "text/html", "no-cache", "gzip"};

// The files change only with a firmware update, so a day of caching costs nothing
static const pwa_asset_t s_manifest = {manifest_start, manifest_end, "application/manifest+json", "max-age=86400", NULL};
static const pwa_asset_t s_icon_192 = {icon_192_start, icon_192_end, "image/png", "max-age=86400", NULL};
static const pwa_asset_t s_icon_512 = {icon_512_start, icon_512_end, "image/png", "max-age=86400", NULL};
static const pwa_asset_t s_favicon_svg = {favicon_svg_start, favicon_svg_end, "image/svg+xml", "max-age=86400", NULL};
static const pwa_asset_t s_favicon_ico = {favicon_ico_start, favicon_ico_end, "image/x-icon", "max-age=86400", NULL};

static esp_err_t set_header(httpd_req_t *req, const char *name, const char *value)
{
    esp_err_t err = httpd_resp_set_hdr(req, name, value);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s: setting %s failed: %s", req->uri, name, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t handler_asset(httpd_req_t *req)
{
    const pwa_asset_t *asset = req->user_ctx;
    esp_err_t err = httpd_resp_set_type(req, asset->content_type);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s: setting Content-Type failed: %s", req->uri, esp_err_to_name(err));
        return err;
    }
    if (asset->content_encoding != NULL) {
        err = set_header(req, "Content-Encoding", asset->content_encoding);
        if (err != ESP_OK) return err;
    }
    err = set_header(req, "Cache-Control", asset->cache_control);
    if (err != ESP_OK) return err;
    return httpd_resp_send(req, (const char *)asset->start, asset->end - asset->start);
}

static const httpd_uri_t uri_index = {
    .uri = "/", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_index
};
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
static const httpd_uri_t uri_favicon_svg = {
    .uri = "/favicon.svg", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_favicon_svg
};
static const httpd_uri_t uri_favicon_ico = {
    .uri = "/favicon.ico", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_favicon_ico
};

esp_err_t pwa_assets_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_index, &uri_manifest, &uri_icon_192, &uri_icon_512, &uri_favicon_svg, &uri_favicon_ico
    };
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}

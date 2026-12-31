#include "pwa_assets.h"
#include "http_api.h"
#include "esp_log.h"
#include <stdint.h>

static const char *TAG = "pwa_assets";

extern const uint8_t index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_gz_end[] asm("_binary_index_html_gz_end");
extern const uint8_t panel_css_gz_start[] asm("_binary_panel_css_gz_start");
extern const uint8_t panel_css_gz_end[] asm("_binary_panel_css_gz_end");
extern const uint8_t app_js_gz_start[] asm("_binary_app_js_gz_start");
extern const uint8_t app_js_gz_end[] asm("_binary_app_js_gz_end");
extern const uint8_t tablet_html_gz_start[] asm("_binary_tablet_html_gz_start");
extern const uint8_t tablet_html_gz_end[] asm("_binary_tablet_html_gz_end");
extern const uint8_t theme_css_gz_start[] asm("_binary_theme_css_gz_start");
extern const uint8_t theme_css_gz_end[] asm("_binary_theme_css_gz_end");
extern const uint8_t tablet_css_gz_start[] asm("_binary_tablet_css_gz_start");
extern const uint8_t tablet_css_gz_end[] asm("_binary_tablet_css_gz_end");
extern const uint8_t before_workout_css_gz_start[] asm("_binary_before_workout_css_gz_start");
extern const uint8_t before_workout_css_gz_end[] asm("_binary_before_workout_css_gz_end");
extern const uint8_t workout_chart_css_gz_start[] asm("_binary_workout_chart_css_gz_start");
extern const uint8_t workout_chart_css_gz_end[] asm("_binary_workout_chart_css_gz_end");
extern const uint8_t tablet_js_gz_start[] asm("_binary_tablet_js_gz_start");
extern const uint8_t tablet_js_gz_end[] asm("_binary_tablet_js_gz_end");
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
extern const uint8_t barlow_latin_500_start[] asm("_binary_barlow_latin_500_woff2_start");
extern const uint8_t barlow_latin_500_end[] asm("_binary_barlow_latin_500_woff2_end");
extern const uint8_t barlow_latin_600_start[] asm("_binary_barlow_latin_600_woff2_start");
extern const uint8_t barlow_latin_600_end[] asm("_binary_barlow_latin_600_woff2_end");
extern const uint8_t barlow_latin_ext_500_start[] asm("_binary_barlow_latin_ext_500_woff2_start");
extern const uint8_t barlow_latin_ext_500_end[] asm("_binary_barlow_latin_ext_500_woff2_end");
extern const uint8_t barlow_latin_ext_600_start[] asm("_binary_barlow_latin_ext_600_woff2_start");
extern const uint8_t barlow_latin_ext_600_end[] asm("_binary_barlow_latin_ext_600_woff2_end");
extern const uint8_t barlow_condensed_latin_600_start[] asm("_binary_barlow_condensed_latin_600_woff2_start");
extern const uint8_t barlow_condensed_latin_600_end[] asm("_binary_barlow_condensed_latin_600_woff2_end");

typedef struct {
    const uint8_t *start;
    const uint8_t *end;
    const char *content_type;
    const char *cache_control;
    const char *content_encoding; // NULL: sent as is
} pwa_asset_t;

// The panel and the tablet page must load the page, styles and script of newly flashed firmware at once
static const pwa_asset_t s_index = {
    .start = index_html_gz_start, .end = index_html_gz_end,
    .content_type = "text/html", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_panel_css = {
    .start = panel_css_gz_start, .end = panel_css_gz_end,
    .content_type = "text/css", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_app_js = {
    .start = app_js_gz_start, .end = app_js_gz_end,
    .content_type = "text/javascript", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_tablet = {
    .start = tablet_html_gz_start, .end = tablet_html_gz_end,
    .content_type = "text/html", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_theme_css = {
    .start = theme_css_gz_start, .end = theme_css_gz_end,
    .content_type = "text/css", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_tablet_css = {
    .start = tablet_css_gz_start, .end = tablet_css_gz_end,
    .content_type = "text/css", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_before_workout_css = {
    .start = before_workout_css_gz_start, .end = before_workout_css_gz_end,
    .content_type = "text/css", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_workout_chart_css = {
    .start = workout_chart_css_gz_start, .end = workout_chart_css_gz_end,
    .content_type = "text/css", .cache_control = "no-cache", .content_encoding = "gzip"
};
static const pwa_asset_t s_tablet_js = {
    .start = tablet_js_gz_start, .end = tablet_js_gz_end,
    .content_type = "text/javascript", .cache_control = "no-cache", .content_encoding = "gzip"
};

// The remaining files change only with a firmware update, so a day of caching costs nothing
#define CACHE_FOR_A_DAY "max-age=86400"

static const pwa_asset_t s_manifest = {
    .start = manifest_start, .end = manifest_end,
    .content_type = "application/manifest+json", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_icon_192 = {
    .start = icon_192_start, .end = icon_192_end,
    .content_type = "image/png", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_icon_512 = {
    .start = icon_512_start, .end = icon_512_end,
    .content_type = "image/png", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_favicon_svg = {
    .start = favicon_svg_start, .end = favicon_svg_end,
    .content_type = "image/svg+xml", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_favicon_ico = {
    .start = favicon_ico_start, .end = favicon_ico_end,
    .content_type = "image/x-icon", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_barlow_latin_500 = {
    .start = barlow_latin_500_start, .end = barlow_latin_500_end,
    .content_type = "font/woff2", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_barlow_latin_600 = {
    .start = barlow_latin_600_start, .end = barlow_latin_600_end,
    .content_type = "font/woff2", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_barlow_latin_ext_500 = {
    .start = barlow_latin_ext_500_start, .end = barlow_latin_ext_500_end,
    .content_type = "font/woff2", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_barlow_latin_ext_600 = {
    .start = barlow_latin_ext_600_start, .end = barlow_latin_ext_600_end,
    .content_type = "font/woff2", .cache_control = CACHE_FOR_A_DAY
};
static const pwa_asset_t s_barlow_condensed_latin_600 = {
    .start = barlow_condensed_latin_600_start, .end = barlow_condensed_latin_600_end,
    .content_type = "font/woff2", .cache_control = CACHE_FOR_A_DAY
};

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
static const httpd_uri_t uri_panel_css = {
    .uri = "/panel.css", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_panel_css
};
static const httpd_uri_t uri_app_js = {
    .uri = "/app.js", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_app_js
};
static const httpd_uri_t uri_tablet = {
    .uri = "/tablet", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_tablet
};
static const httpd_uri_t uri_theme_css = {
    .uri = "/theme.css", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_theme_css
};
static const httpd_uri_t uri_tablet_css = {
    .uri = "/tablet.css", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_tablet_css
};
static const httpd_uri_t uri_before_workout_css = {
    .uri = "/before-workout.css", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_before_workout_css
};
static const httpd_uri_t uri_workout_chart_css = {
    .uri = "/workout-chart.css", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_workout_chart_css
};
static const httpd_uri_t uri_tablet_js = {
    .uri = "/tablet.js", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_tablet_js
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
static const httpd_uri_t uri_barlow_latin_500 = {
    .uri = "/fonts/barlow-latin-500.woff2", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_barlow_latin_500
};
static const httpd_uri_t uri_barlow_latin_600 = {
    .uri = "/fonts/barlow-latin-600.woff2", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_barlow_latin_600
};
static const httpd_uri_t uri_barlow_latin_ext_500 = {
    .uri = "/fonts/barlow-latin-ext-500.woff2", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_barlow_latin_ext_500
};
static const httpd_uri_t uri_barlow_latin_ext_600 = {
    .uri = "/fonts/barlow-latin-ext-600.woff2", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_barlow_latin_ext_600
};
static const httpd_uri_t uri_barlow_condensed_latin_600 = {
    .uri = "/fonts/barlow-condensed-latin-600.woff2", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_barlow_condensed_latin_600
};

esp_err_t pwa_assets_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_index, &uri_panel_css, &uri_app_js, &uri_manifest, &uri_icon_192, &uri_icon_512,
        &uri_favicon_svg, &uri_favicon_ico, &uri_tablet, &uri_theme_css, &uri_tablet_css,
        &uri_before_workout_css, &uri_workout_chart_css, &uri_tablet_js,
        &uri_barlow_latin_500, &uri_barlow_latin_600, &uri_barlow_latin_ext_500, &uri_barlow_latin_ext_600,
        &uri_barlow_condensed_latin_600
    };
    return http_api_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}

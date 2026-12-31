// Routes of the web files embedded in the firmware: the right file, type and caching under each address;
// setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_pwa_assets
#include <string.h>
#include <unity.h>
#include "http_fakes.h"

// The ESP layer is built against the stand-in headers of test/support/idf
#include "../../components/web_server/http_api.c"
// The native build uses plain C11, which has no asm keyword
#define asm __asm__
#include "../../components/web_server/pwa_assets.c"

// The build embeds each file between two symbols; here the content of a file is its own name
#define EMBED(symbol, name) \
    __asm__(".pushsection .rodata\n" \
            ".globl _binary_" symbol "_start\n_binary_" symbol "_start:\n.ascii \"" name "\"\n" \
            ".globl _binary_" symbol "_end\n_binary_" symbol "_end:\n.byte 0\n" \
            ".popsection\n")

EMBED("index_html_gz", "index.html.gz");
EMBED("panel_css_gz", "panel.css.gz");
EMBED("app_js_gz", "app.js.gz");
EMBED("tablet_html_gz", "tablet.html.gz");
EMBED("theme_css_gz", "theme.css.gz");
EMBED("tablet_css_gz", "tablet.css.gz");
EMBED("before_workout_css_gz", "before-workout.css.gz");
EMBED("workout_chart_css_gz", "workout-chart.css.gz");
EMBED("tablet_js_gz", "tablet.js.gz");
EMBED("manifest_webmanifest", "manifest.webmanifest");
EMBED("icon_192_png", "icon-192.png");
EMBED("icon_512_png", "icon-512.png");
EMBED("favicon_svg", "favicon.svg");
EMBED("favicon_ico", "favicon.ico");
EMBED("barlow_latin_500_woff2", "barlow-latin-500.woff2");
EMBED("barlow_latin_600_woff2", "barlow-latin-600.woff2");
EMBED("barlow_latin_ext_500_woff2", "barlow-latin-ext-500.woff2");
EMBED("barlow_latin_ext_600_woff2", "barlow-latin-ext-600.woff2");
EMBED("barlow_condensed_latin_600_woff2", "barlow-condensed-latin-600.woff2");

void setUp(void)
{
    http_fakes_reset();
    TEST_ASSERT_EQUAL_INT(ESP_OK, pwa_assets_register(NULL));
}

void tearDown(void) {}

static void assert_fresh_gzip_file(const char *uri, const char *file, const char *content_type)
{
    http_fakes_get(uri);

    http_fakes_assert_response("200 OK", file);
    TEST_ASSERT_EQUAL_STRING(content_type, http_fakes_content_type());
    TEST_ASSERT_EQUAL_STRING("gzip", http_fakes_header("Content-Encoding"));
    TEST_ASSERT_EQUAL_STRING("no-cache", http_fakes_header("Cache-Control"));
}

static void test_tablet_page_files(void)
{
    assert_fresh_gzip_file("/tablet", "tablet.html.gz", "text/html");
    assert_fresh_gzip_file("/theme.css", "theme.css.gz", "text/css");
    assert_fresh_gzip_file("/tablet.css", "tablet.css.gz", "text/css");
    assert_fresh_gzip_file("/before-workout.css", "before-workout.css.gz", "text/css");
    assert_fresh_gzip_file("/workout-chart.css", "workout-chart.css.gz", "text/css");
    assert_fresh_gzip_file("/tablet.js", "tablet.js.gz", "text/javascript");
}

static void test_each_embedded_file_has_one_route(void)
{
    TEST_ASSERT_EQUAL_size_t(19, http_fakes_route_count());
}

static void test_panel_files_stay_at_their_addresses(void)
{
    assert_fresh_gzip_file("/", "index.html.gz", "text/html");
    assert_fresh_gzip_file("/panel.css", "panel.css.gz", "text/css");
    assert_fresh_gzip_file("/app.js", "app.js.gz", "text/javascript");
}

static void assert_cached_plain_file(const char *uri, const char *file, const char *content_type)
{
    http_fakes_get(uri);

    http_fakes_assert_response("200 OK", file);
    TEST_ASSERT_EQUAL_STRING(content_type, http_fakes_content_type());
    TEST_ASSERT_NULL(http_fakes_header("Content-Encoding"));
    TEST_ASSERT_EQUAL_STRING("max-age=86400", http_fakes_header("Cache-Control"));
}

static void test_icon_is_sent_as_is_and_cached_for_a_day(void)
{
    assert_cached_plain_file("/icon-192.png", "icon-192.png", "image/png");
}

static void test_fonts_are_sent_as_they_are_and_cached_for_a_day(void)
{
    assert_cached_plain_file("/fonts/barlow-latin-500.woff2", "barlow-latin-500.woff2", "font/woff2");
    assert_cached_plain_file("/fonts/barlow-latin-600.woff2", "barlow-latin-600.woff2", "font/woff2");
    assert_cached_plain_file("/fonts/barlow-latin-ext-500.woff2", "barlow-latin-ext-500.woff2", "font/woff2");
    assert_cached_plain_file("/fonts/barlow-latin-ext-600.woff2", "barlow-latin-ext-600.woff2", "font/woff2");
    assert_cached_plain_file("/fonts/barlow-condensed-latin-600.woff2", "barlow-condensed-latin-600.woff2",
                             "font/woff2");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tablet_page_files);
    RUN_TEST(test_each_embedded_file_has_one_route);
    RUN_TEST(test_panel_files_stay_at_their_addresses);
    RUN_TEST(test_icon_is_sent_as_is_and_cached_for_a_day);
    RUN_TEST(test_fonts_are_sent_as_they_are_and_cached_for_a_day);
    return UNITY_END();
}

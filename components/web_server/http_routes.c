#include "http_routes.h"
#include "event_log.h"

esp_err_t http_routes_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count)
{
    esp_err_t first_error = ESP_OK;
    for (size_t i = 0; i < count; i++) {
        esp_err_t err = httpd_register_uri_handler(server, routes[i]);
        if (err == ESP_OK) continue;

        event_log('E', "Nie zarejestrowano endpointu %s: %s", routes[i]->uri, esp_err_to_name(err));
        if (first_error == ESP_OK) {
            first_error = err;
        }
    }
    return first_error;
}

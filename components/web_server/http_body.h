#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_http_server.h"

// Reads the whole request body (content_len bytes, in as many parts as it arrives) into buf
// and ends it with a NUL. false when the body is empty, does not fit or is cut off;
// sends no HTTP response.
bool http_body_receive(httpd_req_t *req, char *buf, size_t buf_size);

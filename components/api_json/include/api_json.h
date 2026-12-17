#pragma once

#include <stdbool.h>
#include "cJSON.h"

// Builds the JSON objects of the HTTP API from plain structs.
// No ESP-IDF dependency; the caller owns the returned cJSON tree.

// {"has_control":<bool>,"connected":<bool>}; NULL when out of memory
cJSON *api_json_control_status(bool has_control, bool connected);

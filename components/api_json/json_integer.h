#pragma once

#include <stdbool.h>
#include "cJSON.h"

// true when item is a number with an exact int value; NULL item -> false
bool json_is_integer(const cJSON *item);

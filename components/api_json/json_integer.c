#include "json_integer.h"

// cJSON saturates valueint, so a fraction or an out-of-int value differs from valuedouble
bool json_is_integer(const cJSON *item)
{
    return cJSON_IsNumber(item) && (double)item->valueint == item->valuedouble;
}

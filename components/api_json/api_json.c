#include "api_json.h"

cJSON *api_json_control_status(bool has_control, bool connected)
{
    cJSON *obj = cJSON_CreateObject();
    if (!cJSON_AddBoolToObject(obj, "has_control", has_control)
        || !cJSON_AddBoolToObject(obj, "connected", connected)) {
        cJSON_Delete(obj);
        return NULL;
    }
    return obj;
}

#pragma once

#include "freertos/FreeRTOS.h"

// Native stand-in for FreeRTOS task.h: only what components/web_server uses in tests
void vTaskDelay(TickType_t ticks);

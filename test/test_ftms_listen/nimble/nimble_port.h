#pragma once

#include "nimble/nimble_npl.h"

// Native stand-in for NimBLE nimble_port.h: the queue served by the host task
struct ble_npl_eventq *nimble_port_get_dflt_eventq(void);

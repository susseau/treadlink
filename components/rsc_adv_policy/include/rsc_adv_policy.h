#pragma once

#include <stdbool.h>

// Advertise RSC while Garmin is not connected and the FTMS central is neither
// scanning nor connecting: starting advertising during that GAP procedure
// would abort it. No ESP-IDF dependency.
bool rsc_adv_policy_should_advertise(bool peer_connected, bool central_busy);

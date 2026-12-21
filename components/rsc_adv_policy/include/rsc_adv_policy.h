#pragma once

#include <stdbool.h>

// Advertise RSC while Garmin is not connected and the FTMS central is not
// scanning: starting advertising during a scan would abort it. Listening for
// the treadmill does not hold advertising back. No ESP-IDF dependency.
bool rsc_adv_policy_should_advertise(bool peer_connected, bool central_busy);

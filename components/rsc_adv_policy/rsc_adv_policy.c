#include "rsc_adv_policy.h"

bool rsc_adv_policy_should_advertise(bool peer_connected, bool central_busy)
{
    return !peer_connected && !central_busy;
}

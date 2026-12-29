// TreadLink's own access point (ap) is a chosen mode; ap_fallback means the home network is unreachable
const WIFI_CONNECTIONS = {
  connected: 'ok',
  ap: 'ok',
  connecting: 'connecting',
  ap_fallback: 'problem',
};

function connectionStates(status) {
  return {
    wifi: WIFI_CONNECTIONS[status.wifi_state],
    treadmill: treadmillConnection(status),
    watch: status.garmin_connected ? 'ok' : 'problem',
  };
}

// TreadLink does not answer: only the Wi-Fi is known to be a problem, the rest stays as last seen.
// lastConnections is null or empty when no status has arrived yet.
function silentDeviceStates(lastConnections) {
  return { ...lastConnections, wifi: 'problem' };
}

function treadmillConnection(status) {
  if (status.treadmill_connected) return 'ok';
  return status.reconnecting ? 'connecting' : 'problem';
}

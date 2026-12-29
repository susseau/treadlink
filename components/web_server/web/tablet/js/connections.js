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

function treadmillConnection(status) {
  if (status.treadmill_connected) return 'ok';
  return status.reconnecting ? 'connecting' : 'problem';
}

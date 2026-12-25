let lastLogId = 0;

function updateStatus(d) {
  $('fw-version').textContent = d.version;
  tmConnected = d.treadmill_connected;
  syncWakeLock(tmConnected);
  isMph = d.speed_is_mph;
  workoutState = d.workout.state;
  $('wk-trace').style.display = d.workout.trace_rows > 0 ? 'block' : 'none';
  renderWorkout(d.workout, d.hr_bpm, d.speed_kmh);
  renderConnectionStatus(d);
  renderTreadmillCard(d);
  renderControlCard(d);
  renderDataGridSource(d);
}

function renderConnectionStatus(d) {
  $('dot-tm').className = 'conn-dot ' + (d.treadmill_connected ? 'on' : 'off');
  if (d.treadmill_connected) {
    $('st-tm').textContent = 'Connected';
    $('st-tm').style.color = '';
  } else if (d.reconnecting) {
    $('dot-tm').className = 'conn-dot off';
    $('st-tm').textContent = 'Czekam na bie\u017cni\u0119\u2026';
    $('st-tm').style.color = 'var(--yellow)';
  } else {
    $('st-tm').textContent = 'Disconnected';
    $('st-tm').style.color = '';
  }
  $('dot-gm').className = 'conn-dot ' + (d.garmin_connected ? 'on' : 'off');
  $('st-gm').textContent = d.garmin_connected ? 'Connected' : 'Disconnected';
  renderWifiStatus(d);
}

// A state outside the table (e.g. older firmware without wifi_state) shows as AP mode
function renderWifiStatus(d) {
  const ssid = d.wifi_ssid;
  const byState = {
    connected: ['on', 'Connected to ' + ssid],
    connecting: ['warn', 'Connecting to ' + ssid + '\u2026'],
    ap_fallback: ['warn', 'No connection to ' + ssid + ' \u2014 TreadLink AP on'],
  };
  const [dot, text] = byState[d.wifi_state] || ['idle', 'TreadLink AP'];
  $('dot-wifi').className = 'conn-dot ' + dot;
  $('st-wifi').textContent = text;
}

function renderTreadmillCard(d) {
  $('tm-disconnected').style.display = d.treadmill_connected ? 'none' : (d.reconnecting ? 'none' : '');
  $('tm-connected').style.display = d.treadmill_connected ? '' : 'none';
  $('tm-reconnecting').style.display = (!d.treadmill_connected && d.reconnecting) ? '' : 'none';

  if (d.treadmill_connected) {
    const name = d.treadmill_name || 'Treadmill';
    $('tm-name').textContent = name;
    $('tm-addr').textContent = d.treadmill_addr || '';
    const control = controlLabel(d);
    $('tm-control').textContent = control;
    $('tm-control').style.display = control ? '' : 'none';
    $('scan-list').innerHTML = '';
  } else if (d.reconnecting) {
    $('recon-name').textContent = d.treadmill_name || 'Treadmill';
    $('recon-status').textContent = 'Czekam na bie\u017cni\u0119\u2026';
  }
}

function controlLabel(d) {
  switch (d.control) {
    case 'requesting': return 'Brak sterowania: czekam na bieżnię';
    case 'denied': return 'Brak sterowania: ponawiam za ' + d.control_retry_s + ' s';
    case 'unsupported': return 'Sterowanie niedostępne';
    default: return '';
  }
}

// The control panel shows only when the treadmill supports it
function renderControlCard(d) {
  const showCtrl = d.treadmill_connected && d.has_control;
  $('control-card').style.display = showCtrl ? '' : 'none';
  if (showCtrl) {
    syncControlFromStatus(d);
  } else if (!d.treadmill_connected) {
    setCtrlSpeed(0);
    setCtrlIncline(0);
    $('ctrl-start-btn').textContent = 'Start';
    $('ctrl-start-btn').style.background = '';
  }
}

// Treadmill data first, then simulated data, else an inactive grid
function renderDataGridSource(d) {
  if (d.treadmill_connected) {
    updateDataGrid(d, 'live');
  } else if (simActive) {
    const simData = {
      speed_kmh: simDisplayKmh(),
      cadence_spm: simEstCadence(),
      distance_m: 0,
      incline_pct: simIncline
    };
    updateDataGrid(simData, 'sim');
  } else {
    updateDataGrid(d, 'none');
  }
}

async function poll() {
  let status;
  try {
    const r = await fetch('/api/status');
    if (!r.ok) throw new Error('status HTTP ' + r.status);
    status = await r.json();
  } catch(e) {
    if (workoutState !== 'idle') showToast('Brak połączenia z urządzeniem', false);
    return;
  }
  // A rendering bug is not a lost connection, so it must not show the connection toast
  try {
    updateStatus(status);
  } catch(e) {
    console.error('Status render failed', e);
  }
}

async function pollLog() {
  try {
    const r = await fetch('/api/log?after=' + lastLogId);
    if (!r.ok) return;
    const entries = await r.json();
    const box = $('log-box');
    entries.forEach(e => {
      const div = document.createElement('div');
      div.className = e.level === 'W' ? 'log-w' : e.level === 'E' ? 'log-e' : '';
      div.textContent = e.text;
      box.appendChild(div);
      lastLogId = e.id;
    });
    if (entries.length > 0) box.scrollTop = box.scrollHeight;
  } catch(e) {}
}

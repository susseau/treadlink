async function loadConfig() {
  try {
    const config = await fetchConfig();
    showConfig(config);
    // Only on the page load: a later refresh must not undo the section folded or opened by hand
    $('wk-steps-details').open = config.garmin_url !== '';
  } catch(e) {
    console.warn('Settings not read', e);
  }
}

async function refreshConfig() {
  try {
    showConfig(await fetchConfig());
  } catch(e) {
    console.warn('Settings not read', e);
  }
}

async function fetchConfig() {
  const r = await fetch('/api/config');
  if (!r.ok) throw new Error('GET /api/config answered ' + r.status);
  return r.json();
}

function showConfig(c) {
  $('cfg-factor').value = c.cadence_factor;
  $('cfg-offset').value = c.cadence_offset;
  $('cfg-speed-max').value = c.speed_max_kmh.toFixed(1);
  $('cfg-speed-min').value = c.speed_min_kmh.toFixed(1);
  $('cfg-hr-max').value = c.hr_max_bpm;
  $('cfg-wifi-mode').value = c.wifi_mode;
  $('cfg-ssid').value = c.wifi_ssid || '';
  $('cfg-pass').value = '';
  $('cfg-ota-token').value = '';
  $('cfg-ota-current').value = '';
  $('cfg-ota-disable').checked = false;
  $('ota-current-fields').style.display = c.ota_token_set ? '' : 'none';
  $('cfg-ota-token').placeholder = c.ota_token_set
    ? 'Nowy token OTA — puste pole zachowa obecny'
    : 'Token OTA nieustawiony — OTA wyłączone';
  $('cfg-mph').checked = c.speed_is_mph;
  $('cfg-auto').checked = c.auto_connect;
  $('cfg-garmin-url').value = c.garmin_url;
  toggleStaFields();
}

async function saveConfig() {
  const body = {
    cadence_factor: parseFloat($('cfg-factor').value),
    cadence_offset: parseFloat($('cfg-offset').value),
    speed_max_kmh: parseFloat($('cfg-speed-max').value),
    speed_min_kmh: parseFloat($('cfg-speed-min').value),
    hr_max_bpm: parseFloat($('cfg-hr-max').value),
    wifi_mode: parseInt($('cfg-wifi-mode').value),
    wifi_ssid: $('cfg-ssid').value,
    wifi_pass: $('cfg-pass').value,
    ota_token: $('cfg-ota-token').value,
    ota_token_current: $('cfg-ota-current').value,
    ota_disable: $('cfg-ota-disable').checked,
    speed_is_mph: $('cfg-mph').checked,
    auto_connect: $('cfg-auto').checked
  };
  try {
    const r = await fetch('/api/config', {
      method:'POST', headers:{'Content-Type':'application/json'},
      body: JSON.stringify(body)
    });
    const d = await r.json();
    if (d.restart) {
      showToast('Settings saved, restarting...', true);
    } else if (d.error === 'invalid_limits') {
      showToast('Nieprawidłowe limity', false);
    } else if (d.error === 'invalid_settings') {
      showToast('Nieprawidłowe ustawienia', false);
    } else if (d.error === 'workout_active') {
      showToast('Trening trwa — limity zablokowane', false);
    } else if (d.error === 'invalid_ota_token') {
      showToast('Token OTA: 8–64 znaki bez spacji', false);
    } else if (d.error === 'invalid_token') {
      showToast('Zły obecny token OTA', false);
    } else {
      showToast(r.ok ? 'Settings saved' : 'Save failed', r.ok);
      if (r.ok) refreshConfig();
    }
  } catch(e) { showToast('Save failed', false); }
}

function toggleStaFields() {
  $('sta-fields').style.display = $('cfg-wifi-mode').value === '1' ? '' : 'none';
}

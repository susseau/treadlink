function setVal(id, val, active) {
  const el = $(id);
  el.textContent = val;
  el.className = active ? 'data-val' : 'data-val inactive';
}

function speedToPace(kmh) {
  if (kmh < 0.5) return '--';
  const paceMin = isMph ? (60 / (kmh / 1.60934)) : (60 / kmh);
  const mins = Math.floor(paceMin);
  const secs = Math.round((paceMin - mins) * 60);
  return mins + ':' + (secs < 10 ? '0' : '') + secs;
}

function formatElapsed(totalSec) {
  const secs = totalSec % 60;
  return Math.floor(totalSec / 60) + ':' + (secs < 10 ? '0' : '') + secs;
}

function setDataSource(label) {
  const ids = ['speed','pace','cadence','distance','incline','stride','hr','elapsed'];
  ids.forEach(id => {
    const el = $('src-' + id);
    if (el) el.textContent = label;
  });
}

function updateDataGrid(d, source) {
  if (source === 'none') {
    clearDataGrid();
  } else {
    renderSpeedAndDistance(d);
    renderEffort(d);
  }
  setDataSource(source === 'sim' ? 'SIM' : '');
  if (source === 'live' && d.belt_stopped) $('src-speed').textContent = 'pas stoi';
}

function renderSpeedAndDistance(d) {
  if (isMph) {
    setVal('val-speed', (d.speed_kmh / MPH_TO_KMH).toFixed(1), true);
    $('unit-speed').textContent = 'mph';
    const mi = (d.distance_m / 1609.344);
    setVal('val-distance', mi < 10 ? mi.toFixed(2) : mi.toFixed(1), true);
    $('unit-distance').textContent = 'miles';
  } else {
    setVal('val-speed', d.speed_kmh.toFixed(1), true);
    $('unit-speed').textContent = 'km/h';
    if (d.distance_m < 1000) {
      setVal('val-distance', d.distance_m, true);
      $('unit-distance').textContent = 'metres';
    } else {
      setVal('val-distance', (d.distance_m / 1000).toFixed(2), true);
      $('unit-distance').textContent = 'km';
    }
  }
  setVal('val-pace', speedToPace(d.speed_kmh), true);
  $('unit-pace').textContent = isMph ? 'min/mi' : 'min/km';
}

function renderEffort(d) {
  setVal('val-cadence', d.cadence_spm, true);
  setVal('val-incline', d.incline_pct.toFixed(1), true);
  setOptionalVal('val-stride', d.cadence_spm > 0 && d.speed_kmh > 0.5, () => estimateStrideCm(d));
  setOptionalVal('val-hr', d.hr_bpm > 0, () => d.hr_bpm);
  setOptionalVal('val-elapsed', d.elapsed_s > 0, () => formatElapsed(d.elapsed_s));
}

function setOptionalVal(id, present, value) {
  if (present) {
    setVal(id, value(), true);
  } else {
    setVal(id, '--', false);
  }
}

function estimateStrideCm(d) {
  const speedMps = d.speed_kmh / 3.6;
  return Math.round(speedMps / (d.cadence_spm / 60) * 100);
}

function clearDataGrid() {
  ['val-speed','val-pace','val-cadence','val-distance','val-incline','val-stride','val-hr','val-elapsed']
    .forEach(id => setVal(id, '--', false));
  $('unit-speed').textContent = isMph ? 'mph' : 'km/h';
  $('unit-pace').textContent = isMph ? 'min/mi' : 'min/km';
  $('unit-distance').textContent = isMph ? 'miles' : 'metres';
}

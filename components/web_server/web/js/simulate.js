// --- Simulate ---
let simSpeedKmh = 0;
let simIncline = 0;
let simActive = false;
let simInterval = null;

function simDisplayKmh() { return simSpeedKmh; }
function simEstCadence() {
  // Mirror treadmill_telemetry cadence estimation for display
  if (simSpeedKmh < 0.1) return 0;
  return Math.min(254, Math.max(0, Math.round(simSpeedKmh * 1.4 + 120)));
}

function simSetupSlider() {
  const sl = $('sim-speed');
  sl.min = 0;
  sl.max = ctrlMaxSpeed();
  sl.step = ctrlSpeedStep();
  $('sim-speed-unit').textContent = ctrlSpeedUnit();
}

function simUpdateDisplay() {
  const display = ctrlDisplaySpeed(simSpeedKmh);
  $('sim-speed').value = display;
  $('sim-speed-val').textContent = display.toFixed(1);
  $('sim-speed-unit').textContent = ctrlSpeedUnit();
  $('sim-incline').value = simIncline;
  $('sim-incline-val').textContent = simIncline.toFixed(1);
}

function simAdj(type, delta) {
  if (type === 'speed') {
    const curDisplay = ctrlDisplaySpeed(simSpeedKmh);
    const newDisplay = Math.max(0, Math.min(ctrlMaxSpeed(), curDisplay + delta));
    simSpeedKmh = ctrlToKmh(newDisplay);
    simUpdateDisplay();
  } else {
    simIncline = Math.max(-5, Math.min(15, simIncline + delta));
    simUpdateDisplay();
  }
}

$('sim-speed').addEventListener('input', function() {
  simSpeedKmh = ctrlToKmh(parseFloat(this.value));
  $('sim-speed-val').textContent = parseFloat(this.value).toFixed(1);
});
$('sim-incline').addEventListener('input', function() {
  simIncline = parseFloat(this.value);
  $('sim-incline-val').textContent = simIncline.toFixed(1);
});

async function simSend() {
  try {
    await fetch('/api/simulate', {
      method:'POST', headers:{'Content-Type':'application/json'},
      body: JSON.stringify({speed_kmh: ctrlDisplaySpeed(simSpeedKmh), incline_pct: simIncline})
    });
  } catch(e) {}
}

function simUpdateBanner() {
  const b = $('sim-banner');
  if (simActive) {
    const spd = ctrlDisplaySpeed(simSpeedKmh).toFixed(1);
    const unit = ctrlSpeedUnit();
    b.textContent = 'Simulating ' + spd + ' ' + unit + ', ' + simIncline.toFixed(1) + '% incline';
    b.className = 'sim-banner active';
  } else {
    b.textContent = 'Inactive';
    b.className = 'sim-banner inactive';
  }
}

function simToggle() {
  if (simActive) { simStop(); return; }
  simActive = true;
  $('sim-toggle-btn').textContent = 'Simulating...';
  $('sim-toggle-btn').style.background = 'var(--green)';
  $('sim-toggle-btn').style.color = '#0f1117';
  simUpdateBanner();
  simSend();
  simInterval = setInterval(function() { simSend(); simUpdateBanner(); }, 1000);
}

function simStop() {
  simActive = false;
  if (simInterval) { clearInterval(simInterval); simInterval = null; }
  $('sim-toggle-btn').textContent = 'Start Simulating';
  $('sim-toggle-btn').style.background = '';
  $('sim-toggle-btn').style.color = '';
  simSpeedKmh = 0; simIncline = 0;
  simUpdateDisplay();
  simUpdateBanner();
  fetch('/api/simulate', {
    method:'POST', headers:{'Content-Type':'application/json'},
    body: JSON.stringify({speed_kmh: 0, incline_pct: 0})
  }).catch(()=>{});
}

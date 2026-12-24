// --- Treadmill Control ---
let ctrlSpeedKmh = 0;
let ctrlIncline = 0;
let ctrlUserDragging = false;
let ctrlLastMph = null;

const KMH_TO_MPH = 1 / 1.60934;
const MPH_TO_KMH = 1.60934;

const speedPresets = [
  {label:'Walk', kmh:4}, {label:'Jog', kmh:8}, {label:'Run', kmh:12}, {label:'Sprint', kmh:16}
];

function ctrlDisplaySpeed(kmh) { return isMph ? kmh * KMH_TO_MPH : kmh; }
function ctrlToKmh(display) { return isMph ? display * MPH_TO_KMH : display; }
function ctrlSpeedUnit() { return isMph ? 'mph' : 'km/h'; }
function ctrlMaxSpeed() { return isMph ? 12.5 : 20; }
function ctrlSpeedStep() { return 0.5; }

function ctrlSetupSlider() {
  const sl = $('ctrl-speed');
  sl.min = 0;
  sl.max = ctrlMaxSpeed();
  sl.step = ctrlSpeedStep();
  $('ctrl-speed-unit').textContent = ctrlSpeedUnit();
}

function buildPresets() {
  const c = $('speed-presets');
  c.innerHTML = '';
  speedPresets.forEach(p => {
    const displayVal = ctrlDisplaySpeed(p.kmh);
    const btn = document.createElement('button');
    btn.className = 'ctrl-preset';
    btn.textContent = p.label + ' ' + (isMph ? displayVal.toFixed(1) : displayVal.toFixed(0));
    btn.addEventListener('click', function() {
      setCtrlSpeed(p.kmh);
      sendControl({action:'set_speed', speed_kmh: p.kmh});
    });
    c.appendChild(btn);
  });
}

function setCtrlSpeed(kmh) {
  ctrlSpeedKmh = kmh;
  const display = ctrlDisplaySpeed(kmh);
  $('ctrl-speed').value = display;
  $('ctrl-speed-val').textContent = display.toFixed(1);
  $('ctrl-speed-unit').textContent = ctrlSpeedUnit();
  document.querySelectorAll('.ctrl-preset').forEach((el, i) => {
    el.classList.toggle('active', Math.abs(speedPresets[i].kmh - kmh) < 0.3);
  });
}

function setCtrlIncline(v) {
  ctrlIncline = v;
  $('ctrl-incline').value = v;
  $('ctrl-incline-val').textContent = v.toFixed(1);
}

function ctrlAdj(type, delta) {
  if (type === 'speed') {
    const curDisplay = ctrlDisplaySpeed(ctrlSpeedKmh);
    const newDisplay = Math.max(0, Math.min(ctrlMaxSpeed(), curDisplay + delta));
    const newKmh = ctrlToKmh(newDisplay);
    setCtrlSpeed(newKmh);
    sendControl({action:'set_speed', speed_kmh: newKmh});
  } else {
    const v = Math.max(-5, Math.min(15, ctrlIncline + delta));
    setCtrlIncline(v);
    sendControl({action:'set_incline', incline_pct: v});
  }
}

$('ctrl-speed').addEventListener('input', function() {
  ctrlUserDragging = true;
  const displayVal = parseFloat(this.value);
  ctrlSpeedKmh = ctrlToKmh(displayVal);
  $('ctrl-speed-val').textContent = displayVal.toFixed(1);
  document.querySelectorAll('.ctrl-preset').forEach((el, i) => {
    el.classList.toggle('active', Math.abs(speedPresets[i].kmh - ctrlSpeedKmh) < 0.3);
  });
});
$('ctrl-speed').addEventListener('change', function() {
  ctrlUserDragging = false;
  sendControl({action:'set_speed', speed_kmh: ctrlSpeedKmh});
});

$('ctrl-incline').addEventListener('input', function() {
  ctrlUserDragging = true;
  setCtrlIncline(parseFloat(this.value));
});
$('ctrl-incline').addEventListener('change', function() {
  ctrlUserDragging = false;
  sendControl({action:'set_incline', incline_pct: ctrlIncline});
});

async function sendControl(body) {
  const st = $('ctrl-status');
  try {
    const r = await fetch('/api/control', {
      method:'POST', headers:{'Content-Type':'application/json'},
      body: JSON.stringify(body)
    });
    const d = await r.json();
    if (d.error === 'no_control') {
      st.textContent = 'Treadmill does not support remote control';
      st.style.color = 'var(--red)';
    } else if (d.error) {
      st.textContent = 'Command failed';
      st.style.color = 'var(--red)';
    } else {
      // Show what was sent
      if (body.action === 'set_speed') {
        st.textContent = 'Speed \u2192 ' + ctrlDisplaySpeed(body.speed_kmh).toFixed(1) + ' ' + ctrlSpeedUnit();
      } else if (body.action === 'set_incline') {
        st.textContent = 'Incline \u2192 ' + body.incline_pct.toFixed(1) + '%';
      } else if (body.action === 'start') {
        st.textContent = 'Started';
      } else if (body.action === 'stop') {
        st.textContent = 'Stopped';
      } else {
        st.textContent = 'Sent';
      }
      st.style.color = 'var(--green)';
    }
  } catch(e) {
    st.textContent = 'Connection error';
    st.style.color = 'var(--red)';
  }
}

function ctrlStart() {
  sendControl({action:'start'});
  $('ctrl-start-btn').textContent = 'Running';
  $('ctrl-start-btn').style.background = 'var(--green)';
}
let ctrlStopPending = false;
function ctrlStop() {
  sendControl({action:'stop'});
  setCtrlSpeed(0);
  $('ctrl-start-btn').textContent = 'Start';
  $('ctrl-start-btn').style.background = '';
  ctrlStopPending = true;
  setTimeout(function() { ctrlStopPending = false; }, 5000);
}

function syncControlFromStatus(d) {
  if (!d.has_control || ctrlUserDragging || simActive || ctrlStopPending) return;

  if (ctrlLastMph !== isMph) {
    ctrlLastMph = isMph;
    ctrlSetupSlider();
    buildPresets();
    setCtrlSpeed(ctrlSpeedKmh);
  }

  if (d.treadmill_connected && d.speed_kmh > 0) {
    const step = isMph ? 0.5 * MPH_TO_KMH : 0.5;
    const liveKmh = Math.round(d.speed_kmh / step) * step;
    if (Math.abs(liveKmh - ctrlSpeedKmh) > step * 1.2) {
      setCtrlSpeed(liveKmh);
    }
    if (d.incline_pct !== undefined) {
      const liveInc = Math.round(d.incline_pct * 2) / 2;
      if (Math.abs(liveInc - ctrlIncline) > 0.6) {
        setCtrlIncline(liveInc);
      }
    }
    $('ctrl-start-btn').textContent = 'Running';
    $('ctrl-start-btn').style.background = 'var(--green)';
  }
}

const $ = id => document.getElementById(id);
let isMph = false;
let tmConnected = false;
let workoutState = 'idle';

function showToast(msg, ok) {
  const t = $('toast');
  t.textContent = msg;
  t.className = 'toast show ' + (ok ? 'ok' : 'err');
  setTimeout(() => t.className = 'toast', 2500);
}

function esc(s) { const d = document.createElement('div'); d.textContent = s; return d.innerHTML; }

function toggleSettings() {
  $('settings-body').classList.toggle('open');
  $('settings-toggle').classList.toggle('open');
}
function toggleLog() {
  $('log-body').classList.toggle('open');
  $('log-toggle').classList.toggle('open');
}
function toggleCtrl() {
  $('ctrl-body').classList.toggle('open');
  $('ctrl-toggle').classList.toggle('open');
}
function toggleSim() {
  $('sim-body').classList.toggle('open');
  $('sim-toggle').classList.toggle('open');
}

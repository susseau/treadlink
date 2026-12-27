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

function saveInBrowser(key, text) {
  try {
    localStorage.setItem(key, text);
  } catch(e) {
    // Blocked or full storage only costs the text after a reload; the panel works on without it
    console.warn('Not saved in the browser: ' + key, e);
  }
}

function readFromBrowser(key) {
  try {
    return localStorage.getItem(key) || '';
  } catch(e) {
    // Blocked storage must not stop the rest of the panel from loading
    console.warn('Not restored from the browser: ' + key, e);
    return '';
  }
}

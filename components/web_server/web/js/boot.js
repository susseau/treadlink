ctrlSetupSlider();
buildPresets();

simSetupSlider();
simUpdateBanner();

$('cfg-wifi-mode').addEventListener('change', toggleStaFields);
loadConfig();
restoreWorkoutText();
restoreGarminUrl();

let pollTimer = setInterval(poll, 1000);
let logTimer = setInterval(pollLog, 2000);
poll();
pollLog();

window.addEventListener('beforeunload', function() {
  if (simActive) {
    navigator.sendBeacon('/api/simulate', JSON.stringify({speed_kmh: 0, incline_pct: 0}));
  }
});

document.addEventListener('visibilitychange', function() {
  if (document.hidden) {
    clearInterval(pollTimer);
    clearInterval(logTimer);
  } else {
    poll(); pollLog();
    // Retake the lock at once; a failed first poll after waking must not leave the screen unlocked
    syncWakeLock(tmConnected);
    pollTimer = setInterval(poll, 1000);
    logTimer = setInterval(pollLog, 2000);
  }
});

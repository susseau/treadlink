// wake-lock:start (tools/panel_wake_lock_test.mjs loads this block on its own)
// Keeps the phone screen on while the treadmill is connected; navigator.wakeLock exists only
// over HTTPS, and the browser drops the lock itself when the tab is hidden
let wakeLock = null;
let wakeLockPending = false;
let wakeLockConnected = false;

function wakeLockWanted() {
  return wakeLockConnected && !document.hidden;
}

async function syncWakeLock(connected) {
  wakeLockConnected = connected;
  if (!('wakeLock' in navigator) || wakeLockPending) return;
  if (wakeLockWanted() && !wakeLock) await acquireWakeLock();
  // Also covers a disconnect reported while the request was pending
  if (!wakeLockWanted() && wakeLock) await releaseWakeLock();
}

async function acquireWakeLock() {
  wakeLockPending = true;
  try {
    const lock = await navigator.wakeLock.request('screen');
    lock.addEventListener('release', function() { if (wakeLock === lock) wakeLock = null; });
    wakeLock = lock;
  } catch(e) {
    // A refused lock (battery saver, hidden tab) only costs the screen; the next poll retries
    console.warn('Wake Lock unavailable', e);
  } finally {
    wakeLockPending = false;
  }
}

async function releaseWakeLock() {
  const lock = wakeLock;
  wakeLock = null;
  await lock.release();
}
// wake-lock:end

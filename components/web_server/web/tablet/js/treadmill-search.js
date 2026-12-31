const RESULTS_PAUSE_MS = 2000;
// The scan takes 10 s, so only the last reading, 12 s after its start, has the whole list
const RESULTS_READINGS = 6;

// Connects the saved treadmill, or the only one found when the saved one is not among the results.
// Returns 'connecting', 'not_found', 'several' or 'failed'. Calls onConnecting() once, just before it
// asks the device to connect.
async function searchTreadmill(onConnecting) {
  // Without the saved address it is not known which treadmill belongs to the user
  const config = await readFromDevice('/api/config');
  if (!config) return 'failed';

  const scan = await postToDevice('/api/scan');
  if (scan.error === 'treadmill_connected') return 'connecting';
  if (!scan.ok) return 'failed';

  const { saved, found } = await readScanResults(config.treadmill_addr);
  if (saved) return connectTreadmill(saved, onConnecting);
  if (!found) return 'failed';
  if (found.length === 0) return 'not_found';
  // The page must not guess which of them belongs to the user
  if (found.length > 1) return 'several';
  return connectTreadmill(found[0], onConnecting);
}

// Ends early only with the saved treadmill. found is the last reading, or null when it failed.
async function readScanResults(savedAddress) {
  const scannedAt = performance.now();
  let found = null;
  for (let reading = 1; reading <= RESULTS_READINGS; reading += 1) {
    await waitUntil(scannedAt + reading * RESULTS_PAUSE_MS);
    found = await readFromDevice('/api/scan/results');
    const saved = found?.find(({ addr }) => addr === savedAddress);
    if (saved) return { saved, found };
  }
  return { saved: undefined, found };
}

function waitUntil(time) {
  return new Promise((resolve) => setTimeout(resolve, time - performance.now()));
}

async function connectTreadmill({ addr, addr_type, name }, onConnecting) {
  onConnecting();
  const { ok } = await postToDevice('/api/connect', { addr, addr_type, name });
  return ok ? 'connecting' : 'failed';
}

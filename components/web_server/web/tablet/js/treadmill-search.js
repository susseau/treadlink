const RESULTS_PAUSE_MS = 2000;
// The scan takes 10 s, so only the last reading, 12 s after its start, has the whole list
const RESULTS_READINGS = 6;

// How long connecting locks the search. The device waits for the treadmill without end, and a scan ends
// that waiting, so after a failed search the button has to be tapped again.
const CONNECTING_LIMIT_MS = 15_000;

// Knows what happens while no treadmill is connected, from the statuses and from its own searches.
// state is 'missing', 'searching' or 'connecting'. It has to follow the statuses of a workout too, because
// the limit of connecting also runs while the screen with the search is away.
class TreadmillFinder {
  constructor() {
    this.state = 'missing';
    // The screen with the search, or null while it is away
    this.watcher = null;
    this.isConnected = false;
    this.isReconnecting = false;
    // The last search, until its connecting ends, or null
    this.currentSearch = null;
  }

  // onStateChange(state) gets each new state. onSearchFailure(reason) gets 'not_found', 'several' or
  // 'failed', and only for a search, not when the device connects by itself. onConnected() is called
  // when a status shows a newly connected treadmill.
  watch({ onStateChange, onSearchFailure, onConnected }) {
    this.watcher = { onStateChange, onSearchFailure, onConnected };
  }

  // Connecting goes on without the screen, but nobody waits for a treadmill that is not found yet
  unwatch() {
    this.watcher = null;
    if (this.state === 'searching') this.finish();
  }

  followStatus({ treadmill_connected, reconnecting }) {
    const wasConnected = this.isConnected;
    const wasReconnecting = this.isReconnecting;
    this.isConnected = treadmill_connected;
    // The device tries to connect the saved treadmill by itself
    this.isReconnecting = reconnecting && !treadmill_connected;

    if (this.isConnected && !wasConnected) {
      this.finish();
      this.watcher?.onConnected();
      return;
    }
    // A search ends by its own result or its own limit
    if (this.currentSearch || this.isReconnecting === wasReconnecting) return;

    if (this.isReconnecting) this.startConnecting();
    else this.finish();
  }

  async search() {
    const search = {};
    this.currentSearch = search;
    this.changeState('searching');
    const outcome = await searchTreadmill(() => {
      const isWanted = this.currentSearch === search;
      if (isWanted) this.startConnecting();
      return isWanted;
    });
    // The treadmill can connect, or the screen can go away, before the search ends
    if (this.currentSearch !== search) return;

    if (outcome !== 'connecting') this.failSearch(outcome);
    // The device refused the scan, because it already has the treadmill
    else if (this.state === 'searching') this.startConnecting();
  }

  startConnecting() {
    this.changeState('connecting');
    this.connectingTimer = setTimeout(() => {
      if (this.currentSearch) this.failSearch('failed');
      else this.finish();
    }, CONNECTING_LIMIT_MS);
  }

  failSearch(reason) {
    this.finish();
    this.watcher?.onSearchFailure(reason);
  }

  finish() {
    clearTimeout(this.connectingTimer);
    this.currentSearch = null;
    this.changeState('missing');
  }

  changeState(state) {
    this.state = state;
    this.watcher?.onStateChange(state);
  }
}

// Connects the saved treadmill, or the only one found when the saved one is not among the results.
// Returns 'connecting', 'not_found', 'several' or 'failed'. Calls onConnecting() once, just before it
// asks the device to connect. When that returns false, nobody waits for this search any more, and it ends
// as 'failed' without connecting: the device would save the treadmill as the user's one.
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
  if (!onConnecting()) return 'failed';

  const { ok } = await postToDevice('/api/connect', { addr, addr_type, name });
  return ok ? 'connecting' : 'failed';
}

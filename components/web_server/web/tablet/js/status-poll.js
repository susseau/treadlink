const POLL_PAUSE_MS = 1000;
const REQUEST_TIMEOUT_MS = 3000;
// One failed request can be a passing glitch, so only the second one in a row counts as silence
const FAILURES_UNTIL_SILENCE = 2;
const WIFI_STATES = Object.keys(WIFI_CONNECTIONS);

// Asks for the status while the tab is visible, one request at a time. onStatus(status, askedAtMs) also
// gets the performance.now() from just before the request.
function startStatusPolling({ onStatus, onSilence }) {
  let nextPoll;
  let currentRequest;
  const reportOutcome = createOutcomeReporter({ onStatus, onSilence });

  document.addEventListener('visibilitychange', restart);
  restart();

  function restart() {
    clearTimeout(nextPoll);
    currentRequest?.abort();
    currentRequest = undefined;
    if (!document.hidden) poll();
  }

  async function poll() {
    const request = new AbortController();
    currentRequest = request;
    const askedAtMs = performance.now();
    const status = await requestStatus(request);
    // Hiding the tab ended this request, so it is not a failed one and must not plan the next
    if (currentRequest !== request) return;

    nextPoll = setTimeout(poll, POLL_PAUSE_MS);
    reportOutcome(status, askedAtMs);
  }
}

// The returned function takes the status of each finished request, or null for a failed one
function createOutcomeReporter({ onStatus, onSilence }) {
  let failuresInRow = 0;

  return (status, askedAtMs) => {
    if (status) {
      failuresInRow = 0;
      onStatus(status, askedAtMs);
      return;
    }
    failuresInRow += 1;
    if (failuresInRow === FAILURES_UNTIL_SILENCE) onSilence();
  };
}

// Returns null when the request fails, so that the caller can count failures in a row
async function requestStatus(request) {
  const timeout = setTimeout(() => request.abort(), REQUEST_TIMEOUT_MS);
  try {
    const response = await fetch('/api/status', { signal: request.signal });
    return response.ok ? parseStatus(await response.json()) : null;
  } catch {
    return null;
  } finally {
    clearTimeout(timeout);
  }
}

function parseStatus(body) {
  const isStatus = typeof body?.treadmill_connected === 'boolean'
    && typeof body.reconnecting === 'boolean'
    && typeof body.garmin_connected === 'boolean'
    && WIFI_STATES.includes(body.wifi_state);
  return isStatus ? body : null;
}

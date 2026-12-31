const DEVICE_TIMEOUT_MS = 3000;

// Returns null when the request fails
async function readFromDevice(path) {
  try {
    return await withTimeout(DEVICE_TIMEOUT_MS, async (signal) => {
      const response = await fetch(path, { signal });
      return response.ok ? await response.json() : null;
    });
  } catch (error) {
    console.warn(`Reading ${path} failed`, error);
    return null;
  }
}

// error is the code from the device's answer, 'no_connection' without an answer, or null when the
// command went through or was refused without a code
async function postToDevice(path, body) {
  try {
    return await withTimeout(DEVICE_TIMEOUT_MS, async (signal) => {
      const response = await fetch(path, { method: 'POST', signal, ...jsonContent(body) });
      return { ok: response.ok, error: response.ok ? null : await readErrorCode(response) };
    });
  } catch (error) {
    console.warn(`Sending ${path} failed`, error);
    return { ok: false, error: 'no_connection' };
  }
}

function jsonContent(body) {
  if (body === undefined) return {};
  return { headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) };
}

async function readErrorCode(response) {
  try {
    const { error } = await response.json();
    return error ?? null;
  } catch {
    // The refusal itself is certain, only its reason is not known
    return null;
  }
}

// The time covers the whole answer with its body, so send must read the body too
async function withTimeout(timeoutMs, send) {
  // AbortSignal.timeout is missing in older tablet browsers
  const request = new AbortController();
  const timeout = setTimeout(() => request.abort(), timeoutMs);
  try {
    return await send(request.signal);
  } finally {
    clearTimeout(timeout);
  }
}

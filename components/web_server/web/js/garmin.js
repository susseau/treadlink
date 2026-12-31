const GARMIN_ERRORS = {
  rest_day: 'Dziś dzień odpoczynku',
  no_workout: 'Brak biegu w planie na dziś',
  login_required: 'Zaloguj się ponownie do Garmina na komputerze',
  garmin_error: 'Garmin nie odpowiada, spróbuj później'
};

// Keys are the "reason" that comes with the error unsupported_workout
const GARMIN_UNSUPPORTED_REASONS = {
  no_hr_range: 'Trening ma krok bez zakresu tętna',
  not_timed: 'Trening ma krok bez czasu trwania',
  too_short: 'Krok albo trening jest za krótki',
  too_long: 'Trening jest dłuższy niż 2 godziny',
  too_many_steps: 'Trening ma ponad 64 kroki',
  no_details: 'Garmin nie podał kroków treningu',
  bad_structure: 'Nieznany układ kroków treningu'
};

const GARMIN_NO_CONNECTION = 'Brak połączenia z usługą Garmin';
const GARMIN_URL_INVALID = 'Nieprawidłowy adres usługi Garmin';
const GARMIN_URL_NOT_SAVED = 'Nie udało się zapisać adresu usługi Garmin';
// Longer than the 15 s after which the service itself answers garmin_error
const GARMIN_TIMEOUT_MS = 20000;

async function fetchGarminWorkout() {
  const url = readGarminUrl();
  if (url === '') {
    showToast('Wpisz adres usługi Garmin w ustawieniach', false);
    return;
  }

  setGarminFetching(true);
  const answer = await requestGarminWorkout(url);
  // A refusal clears the field, so an earlier workout cannot pass for today's
  $('wk-steps-json').value = answer.ok ? stringifyForDevice(answer.workout) : '';
  setGarminFetching(false);
  if (!answer.ok) showToast(answer.message, false);
}

// The device accepts at most 4096 B, and 64 steps are longer with indentation or with their kind
function stringifyForDevice(workout) {
  return JSON.stringify(workout, (key, value) => key === 'kind' ? undefined : value);
}

function readGarminUrl() {
  return $('cfg-garmin-url').value.trim().replace(/\/+$/, '');
}

function setGarminFetching(isFetching) {
  $('wk-garmin-fetch').disabled = isFetching;
  setWorkoutTextLocked(isFetching);
}

// Resolves to {ok: true, workout} or to {ok: false, message}
async function requestGarminWorkout(url) {
  // AbortSignal.timeout is missing in older tablet browsers
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), GARMIN_TIMEOUT_MS);
  try {
    const r = await fetch(url + '/api/workout/today', {signal: controller.signal});
    const body = await r.json();
    return r.ok && hasWorkoutShape(body)
      ? {ok: true, workout: body}
      : {ok: false, message: describeGarminRefusal(body)};
  } catch(e) {
    console.warn('Garmin workout not fetched', e);
    return {ok: false, message: GARMIN_NO_CONNECTION};
  } finally {
    clearTimeout(timeout);
  }
}

function describeGarminRefusal(body) {
  const message = body?.error === 'unsupported_workout'
    ? GARMIN_UNSUPPORTED_REASONS[body.reason]
    : GARMIN_ERRORS[body?.error];
  return message || GARMIN_NO_CONNECTION;
}

async function saveGarminUrl() {
  const url = readGarminUrl();
  $('cfg-garmin-url').value = url;
  if (url !== '' && !canBrowserFetch(url)) {
    showToast(GARMIN_URL_INVALID, false);
    return;
  }

  const answer = await postGarminUrl(url);
  if (!answer.ok) {
    showToast(answer.message, false);
    return;
  }
  // Removing the address folds the section only on the next load
  if (url !== '') $('wk-steps-details').open = true;
}

// Only a browser opens the address, so its own rule for the host and the port applies;
// a copy of that rule in the firmware would drift away from it
function canBrowserFetch(url) {
  try {
    const {username, password} = new URL(url);
    // fetch refuses an address with credentials
    return username === '' && password === '';
  } catch(e) {
    return false;
  }
}

// Resolves to {ok: true} or to {ok: false, message}
async function postGarminUrl(url) {
  try {
    const r = await fetch('/api/garmin-url', {
      method:'POST', headers:{'Content-Type':'application/json'},
      body: JSON.stringify({url})
    });
    if (r.ok) return {ok: true};
    const {error} = await r.json();
    // The device refuses a very long address by the size of the body, before it checks the address
    const isUrlRefused = error === 'invalid_settings' || error === 'body_too_large';
    return {ok: false, message: isUrlRefused ? GARMIN_URL_INVALID : GARMIN_URL_NOT_SAVED};
  } catch(e) {
    console.warn('Garmin service address not saved', e);
    return {ok: false, message: GARMIN_URL_NOT_SAVED};
  }
}

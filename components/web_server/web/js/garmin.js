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
const GARMIN_URL_KEY = 'treadlink-garmin-url';
// Longer than the 15 s after which the service itself answers garmin_error
const GARMIN_TIMEOUT_MS = 20000;

let isGarminFetching = false;

async function fetchGarminWorkout() {
  const url = readGarminUrl();
  if (url === '') {
    showToast('Wpisz adres usługi Garmin w ustawieniach', false);
    return;
  }

  setGarminFetching(true);
  const result = await requestGarminWorkout(url);
  // A refusal clears the field, so an earlier workout cannot pass for today's.
  // No indentation: the device accepts at most 4096 B, and 64 indented steps are longer
  $('wk-steps-json').value = result.ok ? JSON.stringify(result.workout) : '';
  setGarminFetching(false);
  if (!result.ok) showToast(result.message, false);
}

function readGarminUrl() {
  return $('cfg-garmin-url').value.trim().replace(/\/+$/, '');
}

function setGarminFetching(isFetching) {
  isGarminFetching = isFetching;
  $('wk-garmin-fetch').disabled = isFetching;
  renderWorkoutPreview();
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

function saveGarminUrl() {
  const url = readGarminUrl();
  $('cfg-garmin-url').value = url;
  saveInBrowser(GARMIN_URL_KEY, url);
  // Removing the address folds the section only on the next load
  if (url !== '') $('wk-steps-details').open = true;
}

function restoreGarminUrl() {
  const url = readFromBrowser(GARMIN_URL_KEY);
  $('cfg-garmin-url').value = url;
  $('wk-steps-details').open = url !== '';
}

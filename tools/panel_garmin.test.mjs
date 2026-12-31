// Tests fetching today's Garmin workout into the steps preview without the kind of a step, its
// refusal messages and the service address saved on the device in the panel from components/web_server/web: index.html with the js/
// scripts from app.js.list. Nothing to clean up: the panel runs on a fake DOM.
// Run: node --test tools/panel_garmin.test.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
import { html, loadPanel } from './panel_harness.mjs';

const SERVICE_URL = 'https://garmin.example.com';

const BASE_WORKOUT = {
  name: 'Baza',
  date: '2026-12-23',
  steps: [{ hr_low: 115, hr_high: 138, duration_s: 2580 }],
};

const YESTERDAY_WORKOUT = {
  name: 'Tempo',
  date: '2026-12-22',
  steps: [{ hr_low: 138, hr_high: 148, duration_s: 480 }],
};

// Answer of GET /api/config without the service address
const DEVICE_CONFIG = {
  treadmill_addr: '',
  treadmill_name: '',
  auto_connect: true,
  cadence_factor: 1.4,
  cadence_offset: 120,
  speed_is_mph: false,
  wifi_mode: 1,
  wifi_ssid: 'dom',
  speed_max_kmh: 11,
  speed_min_kmh: 1.6,
  hr_max_bpm: 175,
  ota_token_set: false,
  garmin_url: '',
};

const NO_CONNECTION = 'Brak połączenia z usługą Garmin';
const INVALID_URL = 'Nieprawidłowy adres usługi Garmin';
const URL_NOT_SAVED = 'Nie udało się zapisać adresu usługi Garmin';

// Lets respond(options) answer today's workout of the Garmin service, rejects the same request
// sent to any other address and leaves the requests to the device pending
function garminServiceFetch(requests, respond) {
  return (url, options) => {
    requests.push({ url, options });
    if (!url.endsWith('/api/workout/today')) return new Promise(() => {});
    if (url !== SERVICE_URL + '/api/workout/today') {
      return Promise.reject(new TypeError(`unexpected service address: ${url}`));
    }
    return respond(options);
  };
}

function jsonAnswer(status, body) {
  return async () => ({ ok: status === 200, status, json: async () => body });
}

function rejectOnAbort({ signal }) {
  return new Promise((_, reject) => {
    signal.addEventListener('abort', () => reject(signal.reason));
  });
}

// Promise.withResolvers needs Node 22, and CI runs the default Node of its runner
function deferred() {
  let resolve;
  const promise = new Promise((resolvePromise) => { resolve = resolvePromise; });
  return { promise, resolve };
}

// Timers that never run on their own; runAfter runs the pending ones set for the given delay
function manualTimers() {
  const pending = new Map();
  let lastId = 0;
  return {
    overrides: {
      setTimeout: (callback, delay) => {
        lastId += 1;
        pending.set(lastId, { callback, delay });
        return lastId;
      },
      clearTimeout: (id) => pending.delete(id),
    },
    runAfter(delay) {
      const due = [...pending.values()].filter((timer) => timer.delay === delay);
      assert.equal(due.length, 1, `pending timers of ${delay} ms`);
      due[0].callback();
    },
  };
}

// Answers the device requests listed in answers, e.g. 'GET /api/config', and leaves others pending
function deviceFetch(requests, answers) {
  return (url, options) => {
    const method = options?.method ?? 'GET';
    requests.push({ url, method, body: options?.body });
    const respond = answers[`${method} ${url}`];
    return respond ? respond() : new Promise(() => {});
  };
}

function postsTo(requests, url) {
  return requests.filter((request) => request.url === url && request.method === 'POST');
}

// Types the address into the settings and saves it; respond answers POST /api/garmin-url
async function saveTypedUrl(typed, respond) {
  const requests = [];
  const panel = loadPanel({
    URL,
    fetch: deviceFetch(requests, { 'POST /api/garmin-url': respond }),
  });
  panel.getElementById('cfg-garmin-url').value = typed;
  await panel.context.saveGarminUrl();
  return { panel, requests };
}

function assertUrlPostedOnce(requests, url) {
  const bodies = postsTo(requests, '/api/garmin-url').map(({ body }) => JSON.parse(body));
  assert.deepEqual(bodies, [{ url }]);
}

// The script loads the settings on its own
async function loadPanelWithConfig(config) {
  const panel = loadPanel({
    fetch: deviceFetch([], {
      'GET /api/config': jsonAnswer(200, config),
      'POST /api/config': jsonAnswer(200, { status: 'saved' }),
    }),
  });
  // Open, so that a section left untouched does not pass for a closed one
  panel.getElementById('wk-steps-details').open = config.garmin_url === '';
  await deviceAnswersSettled();
  return panel;
}

// The fake answers settle before the next macrotask
function deviceAnswersSettled() {
  return new Promise((resolve) => { setImmediate(resolve); });
}

// The service address is typed in and the steps field holds yesterday's valid workout
function loadPanelWithYesterday(overrides) {
  const panel = loadPanel(overrides);
  panel.getElementById('cfg-garmin-url').value = SERVICE_URL;
  pasteWorkout(panel, YESTERDAY_WORKOUT);
  assert.equal(panel.getElementById('wk-steps-start').disabled, false);
  return panel;
}

function assertRefused({ getElementById }, message, label) {
  assert.equal(getElementById('toast').textContent, message, label);
  assert.equal(getElementById('wk-steps-json').value, '', label);
  assert.equal(getElementById('wk-steps-preview').textContent, '', label);
  assert.equal(getElementById('wk-steps-start').disabled, true, label);
}

function assertButtonsDisabled({ getElementById }, { fetchButton, startButton }) {
  assert.equal(getElementById('wk-garmin-fetch').disabled, fetchButton, 'wk-garmin-fetch');
  assert.equal(getElementById('wk-steps-start').disabled, startButton, 'wk-steps-start');
}

function pasteWorkout({ context, getElementById }, workout) {
  getElementById('wk-steps-json').value = JSON.stringify(workout);
  context.renderWorkoutPreview();
}

function previewRows({ getElementById }) {
  return getElementById('wk-steps-preview').textContent.split('\n');
}

function openingTag(id) {
  const tag = html.match(new RegExp(`<[^>]*\\sid="${id}"[^>]*>`));
  assert.ok(tag, `no element with id="${id}"`);
  return tag[0];
}

test('pobrany trening jest w podglądzie i nie startuje', async () => {
  const requests = [];
  const panel = loadPanel({ fetch: garminServiceFetch(requests, jsonAnswer(200, BASE_WORKOUT)) });
  panel.getElementById('cfg-garmin-url').value = SERVICE_URL;

  await panel.context.fetchGarminWorkout();

  const rows = previewRows(panel);
  assert.equal(rows[0], 'Baza · 2026-12-23');
  assert.ok(rows.includes('115–138 · 43:00'), `no "115–138 · 43:00" in ${JSON.stringify(rows)}`);
  assert.equal(panel.getElementById('wk-steps-start').disabled, false);
  assert.equal(requests.filter(({ url }) => url === '/api/workout/start').length, 0);
});

test('rodzaj kroku nie trafia do tekstu treningu', async () => {
  const workout = {
    name: 'Tempo',
    date: '2026-12-26',
    steps: [
      { hr_low: 115, hr_high: 138, duration_s: 600, kind: 'warmup' },
      {
        repeat: 3,
        steps: [
          { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval' },
          { hr_low: 107, hr_high: 122, duration_s: 180, kind: 'recovery' },
        ],
      },
    ],
  };
  const panel = loadPanel({ fetch: garminServiceFetch([], jsonAnswer(200, workout)) });
  panel.getElementById('cfg-garmin-url').value = SERVICE_URL;

  await panel.context.fetchGarminWorkout();

  assert.deepEqual(JSON.parse(panel.getElementById('wk-steps-json').value), {
    name: 'Tempo',
    date: '2026-12-26',
    steps: [
      { hr_low: 115, hr_high: 138, duration_s: 600 },
      {
        repeat: 3,
        steps: [
          { hr_low: 138, hr_high: 148, duration_s: 480 },
          { hr_low: 107, hr_high: 122, duration_s: 180 },
        ],
      },
    ],
  });
});

test('podgląd pokazuje nazwę i datę, które są', () => {
  const steps = [{ hr_low: 115, hr_high: 138, duration_s: 420 }];
  const firstRows = [
    [{ name: 'Tempo', steps }, 'Tempo'],
    [{ date: '2026-12-26', steps }, '2026-12-26'],
    [{ steps }, '115–138 · 7:00'],
    [{ name: 5, steps }, '115–138 · 7:00'],
  ];
  for (const [workout, firstRow] of firstRows) {
    const panel = loadPanel();
    pasteWorkout(panel, workout);
    assert.equal(previewRows(panel)[0], firstRow, JSON.stringify(workout));
  }
});

test('strona ma przycisk i pole adresu', () => {
  assert.ok(openingTag('wk-garmin-fetch').includes('onclick="fetchGarminWorkout()"'));
  openingTag('cfg-garmin-url');
});

test('każda odmowa ma komunikat i czyści pole', async () => {
  const unsupported = (reason) => jsonAnswer(422, { error: 'unsupported_workout', reason });
  const refusals = [
    ['rest_day', jsonAnswer(404, { error: 'rest_day' }), 'Dziś dzień odpoczynku'],
    ['no_workout', jsonAnswer(404, { error: 'no_workout' }), 'Brak biegu w planie na dziś'],
    [
      'login_required',
      jsonAnswer(503, { error: 'login_required' }),
      'Zaloguj się ponownie do Garmina na komputerze',
    ],
    [
      'garmin_error',
      jsonAnswer(502, { error: 'garmin_error' }),
      'Garmin nie odpowiada, spróbuj później',
    ],
    ['no_hr_range', unsupported('no_hr_range'), 'Trening ma krok bez zakresu tętna'],
    ['not_timed', unsupported('not_timed'), 'Trening ma krok bez czasu trwania'],
    ['too_short', unsupported('too_short'), 'Krok albo trening jest za krótki'],
    ['too_long', unsupported('too_long'), 'Trening jest dłuższy niż 2 godziny'],
    ['too_many_steps', unsupported('too_many_steps'), 'Trening ma ponad 64 kroki'],
    ['no_details', unsupported('no_details'), 'Garmin nie podał kroków treningu'],
    ['bad_structure', unsupported('bad_structure'), 'Nieznany układ kroków treningu'],
    ['new_reason', unsupported('new_reason'), NO_CONNECTION],
    ['new_error', jsonAnswer(500, { error: 'new_error' }), NO_CONNECTION],
    ['empty steps', jsonAnswer(200, { steps: [] }), NO_CONNECTION],
    [
      'body is not JSON',
      async () => ({
        ok: true,
        status: 200,
        json: async () => { throw new SyntaxError('Unexpected token'); },
      }),
      NO_CONNECTION,
    ],
    ['rejected fetch', async () => { throw new TypeError('Failed to fetch'); }, NO_CONNECTION],
  ];
  for (const [label, respond, message] of refusals) {
    const panel = loadPanelWithYesterday({ fetch: garminServiceFetch([], respond) });
    await panel.context.fetchGarminWorkout();
    assertRefused(panel, message, label);
  }
});

test('cisza przez 20 s', async () => {
  const timers = manualTimers();
  const panel = loadPanelWithYesterday({
    ...timers.overrides,
    fetch: garminServiceFetch([], rejectOnAbort),
  });

  const fetching = panel.context.fetchGarminWorkout();
  timers.runAfter(20000);
  await fetching;

  assertRefused(panel, NO_CONNECTION);
});

test('cisza w trakcie ciała odpowiedzi', async () => {
  const timers = manualTimers();
  const bodyRead = deferred();
  const respond = async (options) => ({
    ok: true,
    status: 200,
    json: () => {
      bodyRead.resolve();
      return rejectOnAbort(options);
    },
  });
  const panel = loadPanelWithYesterday({
    ...timers.overrides,
    fetch: garminServiceFetch([], respond),
  });

  const fetching = panel.context.fetchGarminWorkout();
  await bodyRead.promise;
  timers.runAfter(20000);
  await fetching;

  assertRefused(panel, NO_CONNECTION);
});

test('brak adresu', async () => {
  const requests = [];
  const panel = loadPanelWithYesterday({
    fetch: garminServiceFetch(requests, jsonAnswer(200, BASE_WORKOUT)),
  });
  panel.getElementById('cfg-garmin-url').value = '';

  await panel.context.fetchGarminWorkout();

  assert.equal(
    panel.getElementById('toast').textContent,
    'Wpisz adres usługi Garmin w ustawieniach',
  );
  assert.equal(requests.filter(({ url }) => url.endsWith('/api/workout/today')).length, 0);
  assert.deepEqual(JSON.parse(panel.getElementById('wk-steps-json').value), YESTERDAY_WORKOUT);
});

test('przyciski w trakcie pobierania', async () => {
  const outcomes = [
    [jsonAnswer(200, BASE_WORKOUT), { fetchButton: false, startButton: false }],
    [jsonAnswer(404, { error: 'rest_day' }), { fetchButton: false, startButton: true }],
  ];
  for (const [respond, disabledAfter] of outcomes) {
    const answered = deferred();
    const panel = loadPanelWithYesterday({
      fetch: garminServiceFetch([], () => answered.promise),
    });

    const fetching = panel.context.fetchGarminWorkout();
    assertButtonsDisabled(panel, { fetchButton: true, startButton: true });
    panel.context.renderWorkoutPreview();
    assertButtonsDisabled(panel, { fetchButton: true, startButton: true });

    answered.resolve(respond());
    await fetching;
    assertButtonsDisabled(panel, disabledAfter);
  }
});

test('adres zapisuje się na urządzeniu', async () => {
  const { panel, requests } = await saveTypedUrl(
    'https://garmin.example.com// ',
    jsonAnswer(200, { status: 'saved' }),
  );

  assertUrlPostedOnce(requests, 'https://garmin.example.com');
  assert.equal(panel.getElementById('cfg-garmin-url').value, 'https://garmin.example.com');
  assert.equal(panel.getElementById('wk-steps-details').open, true);
  assert.equal(postsTo(requests, '/api/config').length, 0);
});

test('adres wraca z urządzenia', async () => {
  const restored = await loadPanelWithConfig({ ...DEVICE_CONFIG, garmin_url: SERVICE_URL });
  assert.equal(restored.getElementById('cfg-garmin-url').value, SERVICE_URL);
  assert.equal(restored.getElementById('wk-steps-details').open, true);

  const empty = await loadPanelWithConfig({ ...DEVICE_CONFIG, garmin_url: '' });
  assert.equal(empty.getElementById('cfg-garmin-url').value, '');
  assert.equal(empty.getElementById('wk-steps-details').open, false);
});

test('zapis ustawień nie zwija ani nie rozwija sekcji kroków', async () => {
  const sectionsSetByHand = [
    { garminUrl: '', open: true },
    { garminUrl: SERVICE_URL, open: false },
  ];
  for (const { garminUrl, open } of sectionsSetByHand) {
    const panel = await loadPanelWithConfig({ ...DEVICE_CONFIG, garmin_url: garminUrl });
    panel.getElementById('wk-steps-details').open = open;
    panel.getElementById('cfg-pass').value = 'nowe-haslo';

    await panel.context.saveConfig();
    await deviceAnswersSettled();

    // The cleared password shows that the settings were read again after the save
    assert.equal(panel.getElementById('cfg-pass').value, '', garminUrl);
    assert.equal(panel.getElementById('wk-steps-details').open, open, garminUrl);
  }
});

test('odmowa zapisu adresu ma komunikat', async () => {
  const refusals = [
    ['invalid_settings', jsonAnswer(400, { error: 'invalid_settings' }), INVALID_URL],
    ['body_too_large', jsonAnswer(413, { error: 'body_too_large' }), INVALID_URL],
    ['save_failed', jsonAnswer(500, { error: 'save_failed' }), URL_NOT_SAVED],
    ['rejected fetch', async () => { throw new TypeError('Failed to fetch'); }, URL_NOT_SAVED],
  ];
  for (const [label, respond, message] of refusals) {
    const { panel } = await saveTypedUrl(SERVICE_URL, respond);
    assert.equal(panel.getElementById('toast').textContent, message, label);
  }
});

test('panel nie wysyła adresu, którego przeglądarka nie otworzy', async () => {
  const unopenable = [
    'garmin.example.com',
    'http://192.168.1.256',
    'https://@',
    'https://nas:abc',
    'https://user:haslo@nas',
  ];
  for (const url of unopenable) {
    const { panel, requests } = await saveTypedUrl(url, jsonAnswer(200, { status: 'saved' }));
    assert.equal(postsTo(requests, '/api/garmin-url').length, 0, url);
    assert.equal(panel.getElementById('toast').textContent, INVALID_URL, url);
  }
});

test('panel przyjmuje adres IPv6', async () => {
  const { requests } = await saveTypedUrl(
    'http://[fd00::10]:8080',
    jsonAnswer(200, { status: 'saved' }),
  );

  assertUrlPostedOnce(requests, 'http://[fd00::10]:8080');
});

test('strona wiąże pole z zapisem', () => {
  assert.ok(openingTag('cfg-garmin-url').includes('onchange="saveGarminUrl()"'));
  assert.equal(openingTag('wk-steps-details'), '<details class="wk-steps" id="wk-steps-details">');
});

// Proves the screens before a workout of the tablet page in components/web_server/web/tablet: fetching
// today's workout from the Garmin service or the reason why it failed, showing its plan and starting it on
// the device, in a headless Chrome with a substituted device and service. The harness removes its
// temporary directory after each page.
// Run: node --test tools/tablet_before_workout.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { pageSetup, refusal, withTabletPage } from './tablet_harness.mjs';

const CONNECTED = {
  wifi_state: 'connected',
  treadmill_connected: true,
  reconnecting: false,
  garmin_connected: true,
  hr_bpm: 142,
  speed_kmh: 9.4,
  incline_pct: 1,
  belt_stopped: false,
};
const IDLE = { ...CONNECTED, workout: { state: 'idle', name: null, duration_s: null } };
const RUNNING = {
  ...CONNECTED,
  workout: {
    state: 'running',
    name: 'Interwały 3 × 8 min',
    remaining_s: 2999,
    duration_s: 3000,
    distance_m: 2,
    step_remaining_s: 419,
  },
};
const PLAN = {
  name: 'Interwały 3 × 8 min',
  date: '2026-12-31',
  steps: [
    { kind: 'warmup', hr_low: 115, hr_high: 138, duration_s: 420 },
    {
      repeat: 3,
      steps: [
        { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 480 },
        { kind: 'recovery', hr_low: 115, hr_high: 138, duration_s: 180 },
      ],
    },
    { kind: 'cooldown', hr_low: 115, hr_high: 138, duration_s: 600 },
  ],
};
const PLAN_FOR_DEVICE = {
  name: 'Interwały 3 × 8 min',
  date: '2026-12-31',
  steps: [
    { hr_low: 115, hr_high: 138, duration_s: 420 },
    {
      repeat: 3,
      steps: [
        { hr_low: 138, hr_high: 148, duration_s: 480 },
        { hr_low: 115, hr_high: 138, duration_s: 180 },
      ],
    },
    { hr_low: 115, hr_high: 138, duration_s: 600 },
  ],
};
const DEVICE_BODY_LIMIT_B = 4096;
const SERVICE_SILENT = 'Usługa treningów nie odpowiada. Sprawdź, czy NAS jest włączony.';

test('przed pobraniem jest zaproszenie', async () => {
  const { screen, fetches } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  });
  assertTexts(screen, ['Gotowy do pobrania', 'Dzisiejszy trening z Garmina']);
  assertButton(screen, { label: 'Pobierz trening', isDisabled: false });
  assert.equal(fetches, 0);
});

test('pobranie pokazuje nazwę, czas i godzinę', async () => {
  const { screen, urls } = await openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return { screen: page.window.readScreen(), urls: page.todayRequests.map(({ url }) => url) };
  });
  assert.deepEqual(urls, ['http://garmin.test/api/workout/today']);
  assertTexts(screen, ['Interwały 3 × 8 min', 'Z Garmina, pobrano o 18:40']);
  assert.equal(screen.duration, '50:00');
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
});

test('końcowy ukośnik adresu nie psuje żądania', async () => {
  const urls = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return page.todayRequests.map(({ url }) => url);
  }, { configReplies: [configWith('http://garmin.test/garmin/')] });
  assert.deepEqual(urls, ['http://garmin.test/garmin/api/workout/today']);
});

test('w trakcie pobierania przycisk jest nieaktywny', async () => {
  const { screen, fetches } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    // Shorter than the answer with the address of the service takes
    await page.wait(10);
    page.window.tapButton('Pobieranie…');
    await page.wait(200);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  }, { todayReplies: ['hang'] });
  assertButton(screen, { label: 'Pobieranie…', isDisabled: true });
  assert.equal(fetches, 1);
});

test('Rozpocznij wysyła plan bez rodzaju kroków', async () => {
  const bodies = await startedWorkoutBodies(PLAN);
  assert.equal(bodies.length, 1);
  assert.deepEqual(JSON.parse(bodies[0]), PLAN_FOR_DEVICE);
  assert.doesNotMatch(bodies[0], /\n|[{,:[] /, 'the body has indentation');
});

test('po odmowie startu można spróbować ponownie', async () => {
  const { afterRefusal, starts } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    const screen = page.window.readScreen();
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return { afterRefusal: screen, starts: page.startRequests.length };
  }, { startReplies: ['error', { status: 'armed' }] });
  assertButton(afterRefusal, { label: 'Rozpocznij', isDisabled: false });
  assert.equal(starts, 2);
});

test('po udanym starcie przycisk czeka na zmianę stanu najwyżej 3 s', async () => {
  assert.deepEqual(await startLockFor({ status: 'armed' }), {
    afterTap: { label: 'Rozpocznij', isDisabled: true },
    beforeLimit: { label: 'Rozpocznij', isDisabled: true },
    afterLimit: { label: 'Rozpocznij', isDisabled: false },
    starts: 1,
  });
});

test('start bez odpowiedzi blokuje przycisk do limitu żądania', async () => {
  assert.deepEqual(await startLockFor('hang'), {
    afterTap: { label: 'Rozpocznij', isDisabled: true },
    beforeLimit: { label: 'Rozpocznij', isDisabled: true },
    afterLimit: { label: 'Rozpocznij', isDisabled: false },
    starts: 1,
  });
});

test('zmiana stanu odblokowuje przycisk przed upływem 3 s', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min'), IDLE];
  const { screen, elapsed } = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.reply(3);
    const elapsedMs = page.requests[2].endedAt - page.startRequests[0].startedAt;
    return { screen: page.window.readScreen(), elapsed: elapsedMs };
  });
  assert.ok(elapsed < 2500, `the state changed ${elapsed} ms after the start`);
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
});

test('bez adresu usługi nie ma żądania', async () => {
  for (const configReply of [configWith(''), 'offline']) {
    const requestCounts = await openPage([IDLE], async (page) => {
      await page.reply(1);
      page.window.tapButton('Pobierz trening');
      await page.wait(200);
      return { configReads: page.configRequests.length, fetches: page.todayRequests.length };
    }, { configReplies: [configReply] });
    const message = `config: ${JSON.stringify(configReply)}`;
    assert.deepEqual(requestCounts, { configReads: 1, fetches: 0 }, message);
  }
});

test('nieudane pobranie podaje przyczynę', async () => {
  const cases = [
    {
      reply: refusal(503, { error: 'login_required' }),
      detail: 'Zaloguj się ponownie do Garmina na komputerze',
    },
    { reply: refusal(502, { error: 'garmin_error' }), detail: 'Garmin nie odpowiada, spróbuj później' },
    { reply: unsupportedWorkout('no_hr_range'), detail: 'Trening ma krok bez zakresu tętna' },
    { reply: unsupportedWorkout('not_timed'), detail: 'Trening ma krok bez czasu trwania' },
    { reply: unsupportedWorkout('too_short'), detail: 'Krok albo trening jest za krótki' },
    { reply: unsupportedWorkout('too_long'), detail: 'Trening jest dłuższy niż 2 godziny' },
    { reply: unsupportedWorkout('too_many_steps'), detail: 'Trening ma ponad 64 kroki' },
    { reply: unsupportedWorkout('no_details'), detail: 'Garmin nie podał kroków treningu' },
    { reply: unsupportedWorkout('bad_structure'), detail: 'Nieznany układ kroków treningu' },
    {
      reply: refusal(422, { error: 'unsupported_workout' }),
      detail: 'TreadLink nie obsługuje tego treningu',
    },
    { reply: unsupportedWorkout('other'), detail: 'TreadLink nie obsługuje tego treningu' },
    { reply: 'offline', detail: SERVICE_SILENT },
    { reply: 'not-json', detail: SERVICE_SILENT },
    { reply: {}, detail: SERVICE_SILENT },
    { reply: refusal(500, { error: 'unknown_error' }), detail: SERVICE_SILENT },
  ];
  for (const { reply, detail } of cases) {
    const { screen } = await fetchAt1842({ todayReplies: [reply] });
    assertFetchFailure(screen, detail);
  }
});

test('usługa bez odpowiedzi kończy się po 20 s', async () => {
  const { screen, request } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(20_500);
    return { screen: page.window.readScreen(), request: page.todayRequests[0] };
  }, { todayReplies: ['hang'] });
  const duration = request.endedAt - request.startedAt;
  assert.ok(Math.abs(duration - 20_000) <= 100, `the request took ${duration} ms`);
  assertFetchFailure(screen, SERVICE_SILENT);
});

test('bez adresu usługi jest prośba o wpisanie', async () => {
  const { screen, fetches } = await fetchAt1842({ configReplies: [configWith('')] });
  assertFetchFailure(screen, 'Wpisz adres usługi Garmin w ustawieniach starego panelu.');
  assert.equal(fetches, 0);
});

test('bez ustawień urządzenia jest inny powód', async () => {
  const { screen } = await fetchAt1842({ configReplies: ['offline'] });
  assertFetchFailure(screen, 'Brak połączenia z TreadLink.');
});

test('ponowienie pobiera plan', async () => {
  const { beforeRetry, afterRetry } = await retryFetch({ todayReplies: ['offline', PLAN] });
  assertButton(beforeRetry, { label: 'Spróbuj ponownie', isDisabled: false });
  assertPlan(afterRetry);
});

test('adres wpisany po błędzie działa bez odświeżania', async () => {
  const { beforeRetry, afterRetry, fetchesBeforeRetry, urls } = await retryFetch({
    configReplies: [configWith(''), configWith('http://garmin.test')],
  });
  assertButton(beforeRetry, { label: 'Spróbuj ponownie', isDisabled: false });
  assert.equal(fetchesBeforeRetry, 0);
  assert.deepEqual(urls, ['http://garmin.test/api/workout/today']);
  assertPlan(afterRetry);
});

test('dzień bez treningu', async () => {
  for (const error of ['rest_day', 'no_workout']) {
    const { screen } = await fetchAt1842({ todayReplies: [refusal(404, { error })] });
    assertTexts(screen, [
      'Dziś bez treningu',
      'W Garminie nie ma planu na dziś. Sprawdzono o 18:42.',
    ]);
    assertButton(screen, { label: 'Sprawdź ponownie', isDisabled: false });
  }
});

test('sprawdzenie ponownie pobiera nowy plan', async () => {
  const { beforeRetry, afterRetry } = await retryFetch({
    todayReplies: [refusal(404, { error: 'rest_day' }), PLAN],
  });
  assertButton(beforeRetry, { label: 'Sprawdź ponownie', isDisabled: false });
  assertPlan(afterRetry);
});

test('w trakcie ponowienia zostaje powód, a przycisk jest nieaktywny', async () => {
  const cases = [
    { reply: 'offline', texts: ['Nie udało się pobrać', SERVICE_SILENT] },
    {
      reply: refusal(404, { error: 'rest_day' }),
      texts: ['Dziś bez treningu', 'W Garminie nie ma planu na dziś. Sprawdzono o 18:42.'],
    },
  ];
  for (const { reply, texts } of cases) {
    const { afterRetry, urls } = await retryFetch({ todayReplies: [reply, 'hang'] });
    assert.equal(urls.length, 2);
    assertTexts(afterRetry, texts);
    assertButton(afterRetry, { label: 'Pobieranie…', isDisabled: true });
  }
});

test('godzina sprawdzenia nie idzie za zegarem', async () => {
  const screen = await openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.setClock('18:50');
    // The page draws the screen again with each status
    await page.reply(page.requests.length + 1);
    return page.window.readScreen();
  }, { todayReplies: [refusal(404, { error: 'rest_day' })] });
  assertTexts(screen, ['W Garminie nie ma planu na dziś. Sprawdzono o 18:42.']);
});

test('obcy trening nie dostaje danych planu', async () => {
  const { fetched, armed } = await screensBeforeAndAfterArming(PLAN, armedWith('Interwały'));
  assertTexts(fetched, ['Interwały 3 × 8 min']);
  assertTexts(armed, ['Interwały']);
  assert.equal(armed.duration, '50:00');
  assertNoFetchTime(armed);
});

test('ta sama nazwa z innym czasem to obcy trening', async () => {
  const { armed } = await screensBeforeAndAfterArming(PLAN, armedWith('Interwały 3 × 8 min', 1800));
  assertTexts(armed, ['Interwały 3 × 8 min']);
  assert.equal(armed.duration, '30:00');
  assertNoFetchTime(armed);
});

test('trening bez nazwy i bez planu na tablecie ma nazwę zastępczą', async () => {
  const screen = await openPage([armedWith(null, 1800)], async (page) => {
    await page.reply(1);
    return page.window.readScreen();
  });
  assertTexts(screen, ['Trening']);
  assert.equal(screen.duration, '30:00');
  assertNoFetchTime(screen);
  assert.deepEqual(screen.buttons.filter(({ label }) => label === 'Rozpocznij'), []);
});

test('ucięta nazwa pasuje do planu', async () => {
  // The device keeps 63 B of a name, which would cut the two bytes of ż in half
  const nameOnDevice = 'a'.repeat(62);
  const plan = { ...PLAN, name: `${nameOnDevice}żółw` };
  const { armed } = await screensBeforeAndAfterArming(plan, armedWith(nameOnDevice));
  assertTexts(armed, [`${nameOnDevice}żółw`, 'Z Garmina, pobrano o 18:40']);
});

test('długi trening mieści się w limicie urządzenia', async () => {
  const step = { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 110 };
  const longWorkout = { name: 'Długi trening', date: '2026-12-31', steps: Array(64).fill(step) };
  assert.ok(
    Buffer.byteLength(JSON.stringify(longWorkout)) > DEVICE_BODY_LIMIT_B,
    'the workout fits in the limit even with the kinds of its steps',
  );

  const [body] = await startedWorkoutBodies(longWorkout);
  const size = Buffer.byteLength(body);
  assert.ok(size <= DEVICE_BODY_LIMIT_B, `the body has ${size} B`);
  assert.equal(JSON.parse(body).steps.length, 64);
});

test('z pobrania do ekranu treningu', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min'), RUNNING];
  const { screen, starts } = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    // The next status, which is the armed one, comes about a second after the first
    page.window.tapButton('Rozpocznij');
    await page.reply(3);
    return { screen: page.window.readScreen(), starts: page.startRequests.length };
  });
  assert.equal(starts, 1);
  assert.ok(screen.numberLabels.includes('Tętno'), `numbers: ${screen.numberLabels.join(', ')}`);
  assertButton(screen, { label: 'Zakończ', isDisabled: false });
});

test('po treningu wraca pobrany plan', async () => {
  const { during, after, fetches } = await openPage([IDLE, RUNNING, IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.setClock('19:35');
    await page.reply(2);
    const workoutScreen = page.window.readScreen();
    await page.reply(3);
    return {
      during: workoutScreen,
      after: page.window.readScreen(),
      fetches: page.todayRequests.length,
    };
  });
  assert.ok(during.numberLabels.includes('Tętno'), `numbers: ${during.numberLabels.join(', ')}`);
  assertTexts(after, ['Interwały 3 × 8 min', 'Z Garmina, pobrano o 18:40']);
  assert.equal(after.duration, '50:00');
  assertButton(after, { label: 'Rozpocznij', isDisabled: false });
  assert.equal(fetches, 1);
});

test('przed pierwszym statusem nic nie widać', async () => {
  const mainCounts = await openPage(['hang', IDLE], async (page) => {
    const countMains = () => page.window.document.querySelectorAll('main').length;
    await page.wait(500);
    const beforeStatus = countMains();
    await page.reply(2);
    return { beforeStatus, afterStatus: countMains() };
  });
  assert.deepEqual(mainCounts, { beforeStatus: 0, afterStatus: 1 });
});

test('komunikat i przycisk stoją tak jak w projekcie', async () => {
  const { title, button } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    return {
      title: page.window.readTextBox('Gotowy do pobrania'),
      button: page.window.readButtonBox('Pobierz trening'),
    };
  });
  assertBox(title, { x: 112, y: 220 }, 'Gotowy do pobrania');
  assertBox(button, { x: 212, y: 528, width: 600, height: 96 }, 'Pobierz trening');
});

function configWith(garmin_url) {
  return { garmin_url, hr_max_bpm: 175, speed_max_kmh: 11, treadmill_addr: '' };
}

function armedWith(name, duration_s = 3000) {
  return { ...CONNECTED, workout: { state: 'armed', name, duration_s } };
}

function unsupportedWorkout(reason) {
  return refusal(422, { error: 'unsupported_workout', reason });
}

function fetchAt1842(options) {
  return openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  }, options);
}

// Fetches the workout at 18:42 and taps the only button of the screen that follows, whatever its label is
function retryFetch(options) {
  return openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const beforeRetry = page.window.readScreen();
    const fetchesBeforeRetry = page.todayRequests.length;
    page.window.tapButton(beforeRetry.buttons[0].label);
    await page.wait(200);
    return {
      beforeRetry,
      fetchesBeforeRetry,
      afterRetry: page.window.readScreen(),
      urls: page.todayRequests.map(({ url }) => url),
    };
  }, options);
}

// Fetches the workout, starts it and returns the bodies of the start requests
function startedWorkoutBodies(workout) {
  return openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return page.startRequests.map(({ body }) => body);
  }, { todayReplies: [workout] });
}

// Starts the fetched plan while the status stays idle, and reads the start button around the 3 s limit.
// Taps it again just before the limit, which a locked button has to ignore.
function startLockFor(startReply) {
  return openPage([IDLE], async (page) => {
    const readStartButton = () => page.window.readScreen().buttons[0];
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    // Shorter than the answer to the start takes
    await page.wait(10);
    const afterTap = readStartButton();
    await page.wait(2790);
    const beforeLimit = readStartButton();
    page.window.tapButton('Rozpocznij');
    await page.wait(500);
    return { afterTap, beforeLimit, afterLimit: readStartButton(), starts: page.startRequests.length };
  }, { startReplies: [startReply] });
}

// Fetches the plan at 18:40, then the device reports the given armed status
function screensBeforeAndAfterArming(plan, armedStatus) {
  return openPage([IDLE, armedStatus], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const fetched = page.window.readScreen();
    await page.reply(2);
    return { fetched, armed: page.window.readScreen() };
  }, { todayReplies: [plan] });
}

function openPage(replies, runScenario, options = {}) {
  const helpers = [boxOf, findButton, findText, visibleButtons, visibleTexts, visibleInMain, shownText];
  const beforeLoad = pageSetup(helpers, [installScreenReaders, installButtonControls]);
  const pageOptions = { replies, todayReplies: [PLAN], startReplies: [{ status: 'armed' }], beforeLoad };
  return withTabletPage({ ...pageOptions, ...options }, runScenario);
}

function assertTexts(screen, expectedTexts) {
  for (const text of expectedTexts) {
    assert.ok(screen.texts.includes(text), `no "${text}" among: ${screen.texts.join(' | ')}`);
  }
}

function assertFetchFailure(screen, detail) {
  assertTexts(screen, ['Nie udało się pobrać', detail]);
  assertButton(screen, { label: 'Spróbuj ponownie', isDisabled: false });
}

function assertPlan(screen) {
  assertTexts(screen, ['Interwały 3 × 8 min']);
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
}

function assertNoFetchTime(screen) {
  assert.deepEqual(screen.texts.filter((text) => text.includes('pobrano')), []);
}

function assertButton(screen, expected) {
  const button = screen.buttons.find(({ label }) => label === expected.label);
  assert.deepEqual(button, expected, `buttons: ${JSON.stringify(screen.buttons)}`);
}

function assertBox(box, expected, label) {
  for (const [side, value] of Object.entries(expected)) {
    const isClose = Math.abs(box[side] - value) <= 1;
    assert.ok(isClose, `${label}: ${side} is ${box[side]} px instead of ${value} px`);
  }
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. Scenarios run in the browser too and cannot reach the functions of this file, so the
// installers put the readers and controls on the window.

function installScreenReaders() {
  window.readScreen = () => {
    const numbers = visibleInMain('[role="group"][aria-label]');
    const duration = numbers.find((element) => element.getAttribute('aria-label') === 'Czas treningu');
    return {
      texts: visibleTexts().map(shownText),
      // null when the page does not show the duration
      duration: duration ? shownText(duration) : null,
      numberLabels: numbers.map((element) => element.getAttribute('aria-label')),
      buttons: visibleButtons()
        .map((button) => ({ label: shownText(button), isDisabled: button.disabled })),
    };
  };

  window.readTextBox = (text) => boxOf(findText(text));
}

function installButtonControls() {
  // A disabled button ignores click(), just as it ignores a touch
  window.tapButton = (label) => findButton(label).click();

  window.readButtonBox = (label) => boxOf(findButton(label));
}

function boxOf(element) {
  const { x, y, width, height } = element.getBoundingClientRect();
  return { x, y, width, height };
}

function findButton(label) {
  const button = visibleButtons().find((element) => shownText(element) === label);
  if (!button) throw new Error(`The page has no button "${label}"`);
  return button;
}

function findText(text) {
  const element = visibleTexts().find((candidate) => shownText(candidate) === text);
  if (!element) throw new Error(`The page has no text "${text}"`);
  return element;
}

function visibleButtons() {
  return visibleInMain('button');
}

function visibleTexts() {
  return visibleInMain('*').filter((element) =>
    element.children.length === 0 && element.textContent.trim() !== '');
}

function visibleInMain(selector) {
  const main = document.querySelector('main');
  if (!main) throw new Error('The page has no main');
  return [...main.querySelectorAll(selector)].filter((element) =>
    element.checkVisibility({ visibilityProperty: true, opacityProperty: true }));
}

// innerText puts line breaks between the items of a flex row
function shownText(element) {
  return element.innerText.trim().replace(/\s+/g, ' ');
}

// Proves the screens before a workout of the tablet page in components/web_server/web/tablet: fetching
// today's workout from the Garmin service, showing its plan and starting it on the device, in a headless
// Chrome with a substituted device and service. The harness removes its temporary directory after each
// page.
// Run: node --test tools/tablet_before_workout.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { pageSetup, withTabletPage } from './tablet_harness.mjs';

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

test('bez adresu usługi nie ma żądania', async () => {
  for (const configReply of [configWith(''), 'offline']) {
    const { screen, configReads, fetches } = await openPage([IDLE], async (page) => {
      await page.reply(1);
      page.window.tapButton('Pobierz trening');
      await page.wait(200);
      return {
        screen: page.window.readScreen(),
        configReads: page.configRequests.length,
        fetches: page.todayRequests.length,
      };
    }, { configReplies: [configReply] });
    const message = `config: ${JSON.stringify(configReply)}`;
    assert.deepEqual({ configReads, fetches }, { configReads: 1, fetches: 0 }, message);
    assertTexts(screen, ['Gotowy do pobrania']);
    assertButton(screen, { label: 'Pobierz trening', isDisabled: false });
  }
});

test('obcy trening nie dostaje danych planu', async () => {
  const { fetched, armed } = await screensBeforeAndAfterArming(PLAN, 'Interwały');
  assertTexts(fetched, ['Interwały 3 × 8 min']);
  assertTexts(armed, ['Interwały']);
  assert.equal(armed.duration, '50:00');
  assert.deepEqual(armed.texts.filter((text) => text.includes('pobrano')), []);
});

test('ucięta nazwa pasuje do planu', async () => {
  // The device keeps 63 B of a name, which would cut the two bytes of ż in half
  const nameOnDevice = 'a'.repeat(62);
  const plan = { ...PLAN, name: `${nameOnDevice}żółw` };
  const { armed } = await screensBeforeAndAfterArming(plan, nameOnDevice);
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
  const running = {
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
  const replies = [IDLE, armedWith('Interwały 3 × 8 min'), running];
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

function armedWith(name) {
  return { ...CONNECTED, workout: { state: 'armed', name, duration_s: 3000 } };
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

// Fetches the plan at 18:40, then the device reports an armed workout with the given name
function screensBeforeAndAfterArming(plan, armedName) {
  return openPage([IDLE, armedWith(armedName)], async (page) => {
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

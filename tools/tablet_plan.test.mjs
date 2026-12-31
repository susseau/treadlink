// Proves the plan screen of the tablet page in components/web_server/web/tablet: the texts and places of its
// phases and limits, when the limits are read again, the reason of a refused start, and the wait for the
// belt with its cancel button, in a headless Chrome with a substituted device and Garmin service.
// The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_plan.test.mjs (CHROME_BIN replaces google-chrome)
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
// The name and the duration are those of PLAN
const ARMED = {
  ...CONNECTED,
  workout: { state: 'armed', name: 'Interwały 3 × 8 min', duration_s: 3000 },
};
const WAITING_TEXTS = ['Uruchom pas na bieżni', 'Czas ruszy razem z pasem'];
const FOREIGN_ARMED = {
  ...CONNECTED,
  workout: { state: 'armed', name: 'Z komputera', duration_s: 1800 },
};
const PLAN = planWith([
  { kind: 'warmup', hr_low: 115, hr_high: 138, duration_s: 420 },
  {
    repeat: 3,
    steps: [
      { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 480 },
      { kind: 'recovery', hr_low: 115, hr_high: 138, duration_s: 180 },
    ],
  },
  { kind: 'cooldown', hr_low: 115, hr_high: 138, duration_s: 600 },
]);

test('plan ma wszystkie fazy po kolei', async () => {
  const { phases } = await fetchedScreen(PLAN);
  assert.deepEqual(phases.map(({ name, hrRange, length }) => ({ name, hrRange, length })), [
    { name: 'Rozgrzewka', hrRange: '115–138', length: '7' },
    { name: 'Bieg', hrRange: '138–148', length: '8' },
    { name: '', hrRange: '', length: '3' },
    { name: 'Bieg', hrRange: '138–148', length: '8' },
    { name: '', hrRange: '', length: '3' },
    { name: 'Bieg', hrRange: '138–148', length: '8' },
    { name: '', hrRange: '', length: '3' },
    { name: 'Schłodzenie', hrRange: '115–138', length: '10' },
  ]);
});

test('fazy stoją tak jak w projekcie', async () => {
  const { phases } = await fetchedScreen(PLAN);
  assert.equal(phases.length, 8);
  assertBox(phases[0].box, { x: 32, y: 324, width: 130, height: 76 }, 'phase 1');
  assertBox(phases[1].box, { x: 166, y: 250, width: 149, height: 150 }, 'phase 2');
  assertBox(phases[2].box, { x: 320, y: 324, width: 56, height: 76 }, 'phase 3');
  const end = endOf(phases[7].box);
  assert.ok(Math.abs(end - 992) <= 1, `the last phase ends at ${end} px instead of 992 px`);
});

test('odpoczynek ma nazwę, gdy się mieści', async () => {
  const { phases } = await fetchedScreen(planWith([
    { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 600 },
    { kind: 'rest', hr_low: 115, hr_high: 138, duration_s: 600 },
    { kind: 'recovery', hr_low: 115, hr_high: 138, duration_s: 600 },
  ]));
  assert.deepEqual(phases.map(({ name }) => name), ['Bieg', 'Odpoczynek', 'Odpoczynek']);
});

test('faza bez rodzaju nie ma nazwy', async () => {
  const { phases } = await fetchedScreen(planWith([{ hr_low: 115, hr_high: 138, duration_s: 2580 }]));
  assert.equal(phases.length, 1);
  const [{ name, hrRange, length, box }] = phases;
  assert.deepEqual({ name, hrRange, length }, { name: '', hrRange: '115–138', length: '43' });
  assertBox(box, { height: 76 }, 'the only phase');
});

test('niepełne minuty mają sekundy', async () => {
  const { phases } = await fetchedScreen(planWith([
    { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 90 },
    { kind: 'cooldown', hr_low: 115, hr_high: 138, duration_s: 90 },
  ]));
  assert.deepEqual(phases.map(({ length }) => length), ['1:30', '1:30']);
});

test('64 fazy mieszczą się na ekranie', async () => {
  const step = { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 60 };
  const { phases } = await fetchedScreen(planWith(Array(64).fill(step)));
  assert.equal(phases.length, 64);
  phases.forEach(({ name, hrRange, length, box }, index) => {
    assert.ok(box.width > 0, `phase ${index + 1} has no width`);
    const texts = { name, hrRange, length };
    assert.deepEqual(texts, { name: '', hrRange: '', length: '' }, `phase ${index + 1}`);
  });
  const end = endOf(phases[63].box);
  // Chrome rounds each width to 1/64 px, so 64 of them can add up to a bit more
  assert.ok(end <= 992.5, `the last phase ends at ${end} px, after 992 px`);
});

test('limity pochodzą z urządzenia', async () => {
  const { limits } = await fetchedScreen(PLAN);
  assertLimits(limits, { 'Limit tętna': '175 maks. bpm', 'Limit prędkości': '11,0 maks. km/h' });
  assertBox(limits['Limit tętna'].box, { x: 0, y: 428, width: 212, height: 212 }, 'Limit tętna');
  assertBox(limits['Limit prędkości'].box, { x: 812, y: 428, width: 212, height: 212 }, 'Limit prędkości');
});

test('bez ustawień limity to kreska', async () => {
  const { limits } = await armedScreen({ configReplies: ['offline'] });
  assert.equal(limits['Limit tętna']?.value, '–');
  assert.equal(limits['Limit prędkości']?.value, '–');
});

test('limity są świeże po treningu', async () => {
  const { before, after } = await openPage([IDLE, RUNNING, IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const fetched = page.window.readPlanScreen();
    await page.reply(3);
    await page.wait(200);
    return { before: fetched, after: page.window.readPlanScreen() };
  }, { configReplies: [configWithHeartRateLimit(175), configWithHeartRateLimit(185)] });
  assertLimits(before.limits, { 'Limit tętna': '175 maks. bpm' });
  assertLimits(after.limits, { 'Limit tętna': '185 maks. bpm' });
});

test('limity są świeże po odmowie startu', async () => {
  const { before, after } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const fetched = page.window.readPlanScreen();
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return { before: fetched, after: page.window.readPlanScreen() };
  }, {
    configReplies: [configWithHeartRateLimit(175), configWithHeartRateLimit(185)],
    startReplies: [refusal(400, { error: 'invalid_workout' })],
  });
  assertLimits(before.limits, { 'Limit tętna': '175 maks. bpm' });
  assertLimits(after.limits, { 'Limit tętna': '185 maks. bpm' });
});

test('spóźniony odczyt nie zastępuje nowszych limitów', async () => {
  const { fresh, configReads, late } = await openPage([IDLE, RUNNING, IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.reply(3);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    const refused = page.window.readPlanScreen();
    // The page gives up on the hanging read after 3 s
    await page.wait(3100);
    const hasEnded = page.configRequests.map(({ endedAt }) => endedAt !== undefined);
    return { fresh: refused, configReads: hasEnded, late: page.window.readPlanScreen() };
  }, {
    configReplies: [configWithHeartRateLimit(175), 'hang', configWithHeartRateLimit(185)],
    startReplies: [refusal(400, { error: 'invalid_workout' })],
  });
  assertLimits(fresh.limits, { 'Limit tętna': '185 maks. bpm' });
  assert.deepEqual(configReads, [true, true, true]);
  assertLimits(late.limits, { 'Limit tętna': '185 maks. bpm' });
});

test('obcy trening nie ma faz', async () => {
  const { name, duration, phases, limits } = await armedScreen();
  assert.equal(name, 'Z komputera');
  assert.equal(duration, '30:00');
  assertLimits(limits, { 'Limit tętna': '175 maks. bpm', 'Limit prędkości': '11,0 maks. km/h' });
  assert.deepEqual(phases, []);
});

test('po starcie ekran czeka na pas', async () => {
  const { fetched, waiting } = await openPage([IDLE, ARMED], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const beforeStart = page.window.readPlanScreen();
    // The next status, which is the armed one, comes about a second after the first
    page.window.tapButton('Rozpocznij');
    await page.reply(2);
    return { fetched: beforeStart, waiting: page.window.readPlanScreen() };
  });
  assert.deepEqual(waitingTextsOf(waiting), WAITING_TEXTS);
  assert.deepEqual(waiting.buttons, [{ label: 'Anuluj', isDisabled: false }]);
  assert.equal(waiting.phases.length, 8);
  assert.deepEqual(waiting.phases, fetched.phases);
  assertLimits(waiting.limits, { 'Limit tętna': '175 maks. bpm', 'Limit prędkości': '11,0 maks. km/h' });
});

test('Anuluj wraca do planu', async () => {
  const { screen, stops } = await openPage([IDLE, ARMED, IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.reply(2);
    page.window.tapButton('Anuluj');
    await page.reply(3);
    return { screen: page.window.readPlanScreen(), stops: page.stopRequests.length };
  });
  assert.equal(stops, 1);
  assert.equal(screen.name, 'Interwały 3 × 8 min');
  assert.equal(screen.phases.length, 8);
  assert.deepEqual(waitingTextsOf(screen), []);
  assert.deepEqual(commandButtonsOf(screen), [{ label: 'Rozpocznij', isDisabled: false }]);
});

test('drugie dotknięcie Anuluj nic nie wysyła', async () => {
  const stops = await openPage([ARMED], async (page) => {
    await page.reply(1);
    page.window.tapButton('Anuluj');
    await page.wait(100);
    page.window.tapButton('Anuluj');
    await page.wait(100);
    return page.stopRequests.length;
  }, { stopReplies: ['hang'] });
  assert.equal(stops, 1);
});

test('po udanym Anuluj przycisk czeka na zmianę stanu najwyżej 3 s', async () => {
  const { accepted, beforeLimit, afterLimit, isAnswered, stops } = await openPage([ARMED], async (page) => {
    await page.reply(1);
    page.window.tapButton('Anuluj');
    await page.wait(200);
    const afterAnswer = page.window.readPlanScreen();
    const hasAnswer = page.stopRequests[0].endedAt !== undefined;
    await page.wait(2600);
    page.window.tapButton('Anuluj');
    await page.wait(100);
    const lockedScreen = page.window.readPlanScreen();
    await page.wait(300);
    return {
      accepted: afterAnswer,
      beforeLimit: lockedScreen,
      afterLimit: page.window.readPlanScreen(),
      isAnswered: hasAnswer,
      stops: page.stopRequests.length,
    };
  });
  assert.equal(isAnswered, true);
  assert.deepEqual(accepted.buttons, [{ label: 'Anuluj', isDisabled: true }]);
  assert.deepEqual(beforeLimit.buttons, [{ label: 'Anuluj', isDisabled: true }]);
  assert.equal(stops, 1);
  assert.deepEqual(afterLimit.buttons, [{ label: 'Anuluj', isDisabled: false }]);
  assert.deepEqual(waitingTextsOf(afterLimit), WAITING_TEXTS);
  assert.deepEqual(problemTextsOf(afterLimit), []);
});

test('nieudane Anuluj mówi o tym', async () => {
  const { failed, retried, stops } = await openPage([ARMED], async (page) => {
    await page.reply(1);
    page.window.tapButton('Anuluj');
    await page.wait(200);
    const afterFailure = page.window.readPlanScreen();
    page.window.tapButton('Anuluj');
    await page.wait(200);
    return {
      failed: afterFailure,
      retried: page.window.readPlanScreen(),
      stops: page.stopRequests.length,
    };
  }, { stopReplies: ['error', 'hang'] });
  assert.deepEqual(problemTextsOf(failed), ['Nie udało się anulować']);
  assert.deepEqual(waitingTextsOf(failed), []);
  assert.deepEqual(failed.buttons, [{ label: 'Anuluj', isDisabled: false }]);
  assert.equal(stops, 2);
  assert.deepEqual(problemTextsOf(retried), []);
  assert.deepEqual(waitingTextsOf(retried), WAITING_TEXTS);
});

test('odmowa startu ma powód', async () => {
  const cases = [
    {
      reply: refusal(400, { error: 'invalid_workout' }),
      reason: 'Trening odrzucony: sprawdź limit tętna',
    },
    { reply: refusal(400, { error: 'no_control' }), reason: 'Brak sterowania bieżnią' },
    { reply: refusal(409, { error: 'workout_active' }), reason: 'Trening już trwa' },
    {
      reply: refusal(413, { error: 'body_too_large' }),
      reason: 'Trening jest za długi dla urządzenia',
    },
    { reply: 'offline', reason: 'Brak połączenia z TreadLink' },
    { reply: 'error', reason: 'Nie udało się rozpocząć treningu' },
  ];
  for (const { reply, reason } of cases) {
    const { screen, startButton } = await refusedStart(reply);
    assert.deepEqual(problemTextsOf(screen), [reason]);
    assert.deepEqual(commandButtonsOf(screen), [{ label: 'Rozpocznij', isDisabled: false }], reason);
    const [{ box }] = screen.problems;
    const end = box.y + box.height;
    assert.ok(end <= startButton.y, `"${reason}" ends at ${end} px, below ${startButton.y} px`);
  }
});

test('powód znika przy następnej próbie', async () => {
  const { refused, retried, starts } = await retriedStart([IDLE], 'hang');
  assert.deepEqual(problemTextsOf(refused), ['Brak sterowania bieżnią']);
  assert.equal(starts, 2);
  assert.deepEqual(problemTextsOf(retried), []);
});

test('powód nie zostaje w oczekiwaniu na pas', async () => {
  const { refused, retried } = await retriedStart([IDLE, ARMED], { status: 'armed' });
  assert.deepEqual(problemTextsOf(refused), ['Brak sterowania bieżnią']);
  assert.deepEqual(waitingTextsOf(retried), WAITING_TEXTS);
  assert.deepEqual(problemTextsOf(retried), []);
});

test('teksty oczekiwania stoją tak jak w projekcie', async () => {
  const { instruction, explanation, button } = await openPage([ARMED], async (page) => {
    await page.reply(1);
    return {
      instruction: page.window.readTextBox('Uruchom pas na bieżni'),
      explanation: page.window.readTextBox('Czas ruszy razem z pasem'),
      button: page.window.readButtonBox('Anuluj'),
    };
  });
  assertBox(instruction, { y: 448 }, 'Uruchom pas na bieżni');
  assertBox(explanation, { y: 494 }, 'Czas ruszy razem z pasem');
  assertBox(button, { x: 212, y: 528, width: 600, height: 96 }, 'Anuluj');
});

function planWith(steps) {
  return { name: 'Interwały 3 × 8 min', date: '2026-12-31', steps };
}

function configWithHeartRateLimit(hr_max_bpm) {
  return { garmin_url: 'http://garmin.test', hr_max_bpm, speed_max_kmh: 11, treadmill_addr: '' };
}

function fetchedScreen(plan) {
  return openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return page.window.readPlanScreen();
  }, { todayReplies: [plan] });
}

// The workout on the device did not come from this tablet
function armedScreen(options) {
  return openPage([FOREIGN_ARMED], async (page) => {
    await page.reply(1);
    await page.wait(200);
    return page.window.readPlanScreen();
  }, options);
}

function refusedStart(startReply) {
  return openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return {
      screen: page.window.readPlanScreen(),
      startButton: page.window.readButtonBox('Rozpocznij'),
    };
  }, { startReplies: [startReply] });
}

// The device refuses the first start with no_control and gives secondReply to the next one.
// The second status comes after both of them.
function retriedStart(replies, secondReply) {
  return openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    const afterRefusal = page.window.readPlanScreen();
    page.window.tapButton('Rozpocznij');
    await page.reply(2);
    return {
      refused: afterRefusal,
      retried: page.window.readPlanScreen(),
      starts: page.startRequests.length,
    };
  }, { startReplies: [refusal(400, { error: 'no_control' }), secondReply] });
}

function openPage(replies, runScenario, options = {}) {
  const helpers = [
    readPhase,
    readLimits,
    readProblems,
    findButton,
    findText,
    shownTexts,
    boxOf,
    visibleInMain,
    isVisible,
    shownText,
  ];
  const beforeLoad = pageSetup(helpers, [installPlanReader, installBoxReaders, installButtonControl]);
  const pageOptions = { replies, todayReplies: [PLAN], startReplies: [{ status: 'armed' }], beforeLoad };
  return withTabletPage({ ...pageOptions, ...options }, runScenario);
}

function waitingTextsOf({ texts }) {
  return texts.filter((text) => WAITING_TEXTS.includes(text));
}

// Without the button that fetches the plan again, which tablet_before_workout.test.mjs is about
function commandButtonsOf({ buttons }) {
  return buttons.filter(({ label }) => !label.startsWith('Z Garmina, pobrano o '));
}

function problemTextsOf({ problems }) {
  return problems.map(({ text }) => text);
}

// Compares only the expected labels, so a test names just the limits it is about
function assertLimits(limits, expected) {
  const compared = Object.keys(expected).map((label) => [label, limits[label]?.text]);
  assert.deepEqual(Object.fromEntries(compared), expected);
}

function assertBox(box, expected, label) {
  for (const [side, value] of Object.entries(expected)) {
    const isClose = Math.abs(box[side] - value) <= 1;
    assert.ok(isClose, `${label}: ${side} is ${box[side]} px instead of ${value} px`);
  }
}

function endOf({ x, width }) {
  return x + width;
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. Scenarios run in the browser too and cannot reach the functions of this file, so the
// installers put the readers and the control on the window.

function installPlanReader() {
  window.readPlanScreen = () => {
    const [name] = visibleInMain('h2');
    const [duration] = visibleInMain('[role="group"][aria-label="Czas treningu"]');
    return {
      name: name ? shownText(name) : null,
      duration: duration ? shownText(duration) : null,
      phases: visibleInMain('ol[aria-label="Fazy treningu"] > li').map(readPhase),
      limits: readLimits(),
      texts: shownTexts(document.querySelector('main')),
      problems: readProblems(),
      buttons: visibleInMain('button')
        .map((button) => ({ label: shownText(button), isDisabled: button.disabled })),
    };
  };
}

function installBoxReaders() {
  window.readTextBox = (text) => boxOf(findText(text));

  window.readButtonBox = (label) => boxOf(findButton(label));
}

function installButtonControl() {
  // A disabled button ignores click(), just as it ignores a touch
  window.tapButton = (label) => findButton(label).click();
}

// The texts of a phase have no labels, so they are told apart by their form: 115–138 is the heart rate
// range, 7 or 1:30 is the length and anything else is the name
function readPhase(phase) {
  const block = phase.querySelector('.phase-block');
  if (!block) throw new Error('A phase has no .phase-block');

  const isRange = (text) => /^\d+–\d+$/.test(text);
  const isLength = (text) => /^\d+(:\d{2})?$/.test(text);
  const texts = shownTexts(phase);
  return {
    name: texts.filter((text) => !isRange(text) && !isLength(text)).join(' '),
    hrRange: texts.filter(isRange).join(' '),
    length: texts.filter(isLength).join(' '),
    box: boxOf(block),
  };
}

function readLimits() {
  return Object.fromEntries(visibleInMain('[role="group"][aria-label^="Limit "]').map((limit) => {
    const value = limit.querySelector('.corner-value');
    if (!value) throw new Error('A limit has no .corner-value');
    const read = { text: shownText(limit), value: shownText(value), box: boxOf(limit) };
    return [limit.getAttribute('aria-label'), read];
  }));
}

// An alert can stay in the page without a text, and then it shows no problem
function readProblems() {
  return visibleInMain('[role="alert"]')
    .map((alert) => ({ text: shownText(alert), box: boxOf(alert) }))
    .filter(({ text }) => text !== '');
}

function findButton(label) {
  const button = visibleInMain('button').find((element) => shownText(element) === label);
  if (!button) throw new Error(`The page has no button "${label}"`);
  return button;
}

function findText(text) {
  // The parts of an icon have no innerText, so elements without a text are left out first
  const element = visibleInMain('*')
    .filter((candidate) => candidate.children.length === 0 && candidate.textContent.trim() !== '')
    .find((candidate) => shownText(candidate) === text);
  if (!element) throw new Error(`The page has no text "${text}"`);
  return element;
}

function shownTexts(element) {
  const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT);
  const texts = [];
  while (walker.nextNode()) {
    const { data, parentElement } = walker.currentNode;
    if (data.trim() !== '' && isVisible(parentElement)) texts.push(data.trim());
  }
  return texts;
}

function boxOf(element) {
  const { x, y, width, height } = element.getBoundingClientRect();
  return { x, y, width, height };
}

function visibleInMain(selector) {
  const main = document.querySelector('main');
  if (!main) throw new Error('The page has no main');
  return [...main.querySelectorAll(selector)].filter(isVisible);
}

function isVisible(element) {
  return element.checkVisibility({ visibilityProperty: true, opacityProperty: true });
}

// innerText puts line breaks between the items of a flex row
function shownText(element) {
  return element.innerText.trim().replace(/\s+/g, ' ');
}

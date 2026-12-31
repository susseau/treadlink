// Proves the phases and the limits on the plan screen of the tablet page in components/web_server/web/tablet:
// their texts, their places and when the limits are read again, in a headless Chrome with a substituted
// device and Garmin service. The harness removes its temporary directory after each page.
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

function openPage(replies, runScenario, options = {}) {
  const helpers = [readPhase, readLimits, shownTexts, boxOf, visibleInMain, isVisible, shownText];
  const beforeLoad = pageSetup(helpers, [installPlanReader, installButtonControl]);
  const pageOptions = { replies, todayReplies: [PLAN], startReplies: [{ status: 'armed' }], beforeLoad };
  return withTabletPage({ ...pageOptions, ...options }, runScenario);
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
// installers put the reader and the control on the window.

function installPlanReader() {
  window.readPlanScreen = () => {
    const [name] = visibleInMain('h2');
    const [duration] = visibleInMain('[role="group"][aria-label="Czas treningu"]');
    return {
      name: name ? shownText(name) : null,
      duration: duration ? shownText(duration) : null,
      phases: visibleInMain('ol[aria-label="Fazy treningu"] > li').map(readPhase),
      limits: readLimits(),
    };
  };
}

function installButtonControl() {
  window.tapButton = (label) => {
    const button = visibleInMain('button').find((element) => shownText(element) === label);
    if (!button) throw new Error(`The page has no button "${label}"`);
    button.click();
  };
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

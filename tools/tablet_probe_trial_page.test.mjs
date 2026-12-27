// Tests that tools/tablet-probe/treadlink-trial.html polls TreadLink, shows the judgement and
// records every event through trace_server.py, on a fake DOM, a fake API and a fake clock.
// The fake API answers only the routes the page may use; any other request fails the test.
// Run: node --test tools/tablet_probe_trial_page.test.mjs
// Cleanup: none needed, every test loads a fresh page in memory.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';
import { setImmediate as nextTurn } from 'node:timers/promises';
import vm from 'node:vm';

const PAGES = new URL('./tablet-probe/', import.meta.url);
const SESSION_PATH = /^\/log\/tl-no5-\d[0-9A-Za-z-]{7,32}$/;
const RECORDING_ERROR = 'Zapis przebiegu nie działa: HTTP 503';
const KEEP_SCREEN_ON = 'Nie wygaszaj ekranu: uśpiona strona nie mierzy.';
const BASE_STATUS = {
  treadmill_connected: true,
  has_control: true,
  belt_stopped: false,
  speed_kmh: 0,
  distance_m: 0,
  elapsed_s: 0,
  incline_pct: 0,
  garmin_connected: false,
  version: '0.1.32',
};

const logEntry = (id, text) => ({ id, level: 'I', text });
const linesOf = body => body.split('\n').filter(Boolean);
const linesWith = (lines, text) => lines.filter(line => line.includes(text));
const json = (status, body) => new Response(JSON.stringify(body), { status });

// Lets the page finish everything that waits for a promise, not for a timer
async function settle() {
  for (let turn = 0; turn < 10; turn++) await nextTurn();
}

// Holds an answer back until the test calls open()
function gate() {
  let open;
  const opened = new Promise((resolve) => { open = resolve; });
  return { opened, open };
}

function fakeTimers(clock) {
  const timers = new Map();
  let lastId = 0;
  return {
    schedule(callback, delay, repeat) {
      timers.set(++lastId, { callback, dueAt: clock.now + delay, repeat });
      return lastId;
    },
    cancel: id => timers.delete(id),
    takeDue(end) {
      const [next] = [...timers].sort(([, a], [, b]) => a.dueAt - b.dueAt);
      if (!next || next[1].dueAt > end) return undefined;
      const [id, { callback, dueAt, repeat }] = next;
      if (repeat) timers.set(id, { callback, dueAt: dueAt + repeat, repeat });
      else timers.delete(id);
      return { callback, dueAt };
    },
  };
}

// The clock stands still unless a test moves it; advance() fires the page's timers on the way
function fakeClock(startMs) {
  const clock = { now: startMs };
  const { schedule, cancel, takeDue } = fakeTimers(clock);
  clock.advance = async (ms) => {
    const end = clock.now + ms;
    for (let timer = takeDue(end); timer; timer = takeDue(end)) {
      clock.now = Math.max(clock.now, timer.dueAt);
      timer.callback();
      await settle();
    }
    clock.now = end;
  };
  clock.globals = {
    performance: { now: () => clock.now },
    setTimeout: (callback, delay = 0) => schedule(callback, delay, 0),
    setInterval: (callback, delay) => schedule(callback, delay, delay),
    clearTimeout: cancel,
    clearInterval: cancel,
  };
  return clock;
}

function answerStatus(api) {
  api.arrive('status');
  return api.status();
}

// TreadLink keeps its log like the firmware: ?after=<n> gives the entries with a higher id
async function answerLog(api, url) {
  api.logQueries.push(url);
  const after = Number(url.split('=')[1]);
  const entries = api.log.filter(entry => entry.id > after);
  // Later than the status answer, also when the page asks for both at once
  await settle();
  await api.logHeld;
  api.arrive('log');
  return json(200, entries);
}

async function answerRecording(api, url, body) {
  api.posts.push({ url, body, lines: linesOf(body), accepted: api.recordingStatus === 204 });
  await api.recordingHeld;
  return new Response(null, { status: api.recordingStatus });
}

function answerControl(api, body) {
  const command = JSON.parse(body);
  api.commands.push(command);
  return api.control(command);
}

async function answerRequest(api, url, { method = 'GET', body } = {}) {
  if (method === 'GET' && url === '/api/status') return answerStatus(api);
  if (method === 'GET' && /^\/api\/log\?after=\d+$/.test(url)) return answerLog(api, url);
  if (method === 'POST' && url === '/api/control') return answerControl(api, body);
  if (method === 'POST' && /^\/log\/[0-9A-Za-z-]{1,40}$/.test(url)) return answerRecording(api, url, body);
  api.unexpected.push(`${method} ${url}`);
  throw new TypeError(`unexpected request: ${method} ${url}`);
}

// answersAt moves the clock to the moment an answer arrives; logHeld and recordingHeld are promises
// the answer waits for
function fakeApi(clock) {
  const api = {
    status: () => json(200, BASE_STATUS),
    control: () => json(200, { status: 'ok' }),
    commands: [],
    log: [],
    recordingStatus: 204,
    answersAt: {},
    logHeld: undefined,
    recordingHeld: undefined,
    logQueries: [],
    posts: [],
    unexpected: [],
  };
  api.arrive = (name) => { clock.now = api.answersAt[name] ?? clock.now; };
  api.fetch = (url, options) => answerRequest(api, url, options);
  api.recorded = () => api.posts.filter(post => post.accepted).flatMap(post => post.lines);
  return api;
}

class FakeElement {
  style = {};
  dataset = {};
  className = '';
  hidden = false;
  disabled = false;
  value = '';
  children = [];
  #text = '';

  get textContent() {
    return this.#text + this.children.map(child => child.textContent).join('');
  }

  set textContent(text) {
    this.#text = String(text);
    this.children = [];
  }

  append(...nodes) {
    this.children.push(...nodes.map(node => (typeof node === 'string' ? { textContent: node } : node)));
  }

  appendChild(node) {
    this.append(node);
    return node;
  }

  replaceChildren(...nodes) {
    this.textContent = '';
    this.append(...nodes);
  }

  setAttribute() {}

  addEventListener() {}
}

function eventTarget() {
  const listeners = [];
  return {
    addEventListener: (type, listener) => listeners.push({ type, listener }),
    dispatch: type => listeners.filter(entry => entry.type === type).forEach(entry => entry.listener({ type })),
  };
}

// Like the browser, takes the lock back when the page is hidden and refuses it until the return
function fakeWakeLock(document) {
  const wakeLock = { requests: 0, sentinels: [] };
  wakeLock.request = async (type) => {
    assert.equal(type, 'screen');
    wakeLock.requests++;
    if (document.visibilityState !== 'visible') throw new Error('NotAllowedError');
    const sentinel = { ...eventTarget(), released: false, release: async () => {} };
    wakeLock.sentinels.push(sentinel);
    return sentinel;
  };
  wakeLock.releaseAll = () => {
    for (const sentinel of wakeLock.sentinels.splice(0)) {
      sentinel.released = true;
      sentinel.dispatch('release');
    }
  };
  return wakeLock;
}

const refusedWakeLock = () => ({
  request: async () => { throw new Error('NotAllowedError'); },
  releaseAll() {},
});

// The page's scripts in document order: a src attribute reads the file, otherwise the inline text
function scriptsOf(html) {
  return [...html.matchAll(/<script(?: src="([^"]+)")?>([\s\S]*?)<\/script>/g)]
    .map(([, src, inline]) => (src ? fs.readFileSync(new URL(src, PAGES), 'utf8') : inline));
}

function fakeDocument(elements) {
  return {
    ...eventTarget(),
    visibilityState: 'visible',
    hidden: false,
    getElementById: id => elements.get(id) ?? null,
    createElement: () => new FakeElement(),
  };
}

function fakeBrowser(html, { beaconAccepted, makeWakeLock }) {
  const elements = new Map([...html.matchAll(/ id="([^"]+)"/g)].map(([, id]) => [id, new FakeElement()]));
  const document = fakeDocument(elements);
  const wakeLock = makeWakeLock(document);
  const beacons = [];
  const navigator = {
    userAgent: 'test',
    language: 'pl',
    sendBeacon: (url, body) => {
      beacons.push({ url, body });
      return beaconAccepted;
    },
    ...(wakeLock && { wakeLock }),
  };
  return { elements, document, wakeLock, beacons, navigator, windowEvents: eventTarget() };
}

function runScripts(html, { browser, clock, api }) {
  const context = vm.createContext({
    ...clock.globals,
    fetch: api.fetch,
    addEventListener: browser.windowEvents.addEventListener,
    document: browser.document,
    navigator: browser.navigator,
    location: { search: '', origin: 'http://laptop:8000', pathname: '/treadlink-trial.html', href: '' },
    localStorage: { getItem: () => null, setItem() {} },
    console,
    AbortController,
    AbortSignal,
    Blob,
    URL,
    URLSearchParams,
  });
  context.window = context;
  for (const script of scriptsOf(html)) vm.runInContext(script, context);
  return context;
}

async function setVisibility({ document, wakeLock, windowEvents }, state) {
  document.visibilityState = state;
  document.hidden = state === 'hidden';
  if (document.hidden) wakeLock.releaseAll();
  document.dispatch('visibilitychange');
  windowEvents.dispatch('visibilitychange');
  await settle();
}

// What a test does to the page and reads from it
function pageDriver(context, { elements, windowEvents, ...browser }) {
  const call = async (code) => {
    await vm.runInContext(code, context);
    await settle();
  };
  const replaceSteps = steps => vm.runInContext('TRIAL_STEPS', context).splice(0, Infinity, ...steps);
  const elementOf = (id) => {
    assert.ok(elements.has(id), `the page has no element ${id}`);
    return elements.get(id);
  };
  const rowElement = (number) => {
    const row = elementOf('steps').children[number - 1];
    assert.ok(row, `the page has no point ${number}`);
    return row;
  };
  const click = async (element) => {
    element.onclick();
    await settle();
  };
  return {
    poll: () => call('poll()'),
    tick: () => call('tick()'),
    flush: () => call('flush()'),
    replaceSteps,
    // The point becomes the first and only one of the trial
    keepOnlyPoint: (number) => {
      const step = vm.runInContext('TRIAL_STEPS', context)[number - 1];
      assert.ok(step, `TRIAL_STEPS has no point ${number}`);
      replaceSteps([step]);
    },
    textOf: id => elementOf(id).textContent,
    visibleTextOf: id => (elementOf(id).hidden ? '' : elementOf(id).textContent),
    rowOfPoint: number => rowElement(number).textContent,
    type: (id, text) => { elementOf(id).value = text; },
    press: id => click(elementOf(id)),
    pressRow: number => click(rowElement(number)),
    answerConfirm: (accepted) => { context.confirm = () => accepted; },
    shownText: () => [...elements.values()].map(element => element.textContent).join('\n'),
    leave: async () => {
      windowEvents.dispatch('pagehide');
      await settle();
    },
    setVisibility: state => setVisibility({ windowEvents, ...browser }, state),
  };
}

async function openPage({ startMs = 0, beaconAccepted = true, makeWakeLock = fakeWakeLock } = {}) {
  const html = fs.readFileSync(new URL('treadlink-trial.html', PAGES), 'utf8');
  const clock = fakeClock(startMs);
  const api = fakeApi(clock);
  const browser = fakeBrowser(html, { beaconAccepted, makeWakeLock });
  const context = runScripts(html, { browser, clock, api });
  await settle();
  return { api, clock, beacons: browser.beacons, wakeLock: browser.wakeLock, ...pageDriver(context, browser) };
}

// The page may swallow a rejected fetch, so the requests the fake API refused are checked here
async function withPage(options, body) {
  const page = await openPage(options);
  await body(page);
  assert.deepEqual(page.api.unexpected, []);
}

test('point 1 turns green on a connected treadmill', () => withPage({}, async (page) => {
  await page.poll();
  await page.tick();

  assert.match(page.rowOfPoint(1), /(?<!NIE)ZALICZONY/);
}));

test('lost connection is shown', () => withPage({}, async (page) => {
  page.api.status = () => json(502, { error: 'treadlink_unreachable', msg: 'TreadLink (tread.local) nie odpowiada' });

  await page.poll();
  await page.tick();

  assert.ok(page.textOf('state').includes('TreadLink (tread.local) nie odpowiada'), page.textOf('state'));
}));

test('status and log entries are recorded with time', () => withPage({ startMs: 4200 }, async (page) => {
  page.api.log = [logEntry(7, 'Treadmill connected')];

  await page.poll();
  await page.flush();

  assert.equal(page.api.posts.length, 1);
  assert.match(page.api.posts[0].url, SESSION_PATH);
  const [statusLine] = linesWith(page.api.recorded(), 'has_control');
  const [entryLine] = linesWith(page.api.recorded(), 'Treadmill connected');
  assert.match(statusLine, /^4200(?![\d.])/);
  assert.match(entryLine, /^4200(?![\d.])/);
}));

test('a log entry is taken once', () => withPage({}, async (page) => {
  page.api.log = [logEntry(7, 'Treadmill connected')];

  await page.poll();
  await page.poll();
  await page.flush();

  assert.deepEqual(page.api.logQueries, ['/api/log?after=0', '/api/log?after=6']);
  assert.equal(linesWith(page.api.recorded(), 'Treadmill connected').length, 1);
}));

// The third poll lets the page read the log from the start either at once or in its next poll
test('an empty answer breaks the log', () => withPage({}, async (page) => {
  page.api.log = [logEntry(6, 'Scan'), logEntry(7, 'Treadmill connected')];
  await page.poll();

  page.api.log = [logEntry(1, 'TreadLink starting')];
  await page.poll();
  await page.poll();
  await page.flush();

  assert.deepEqual(page.api.logQueries.slice(0, 3), ['/api/log?after=0', '/api/log?after=6', '/api/log?after=0']);
  const breaksAndStarts = page.api.recorded()
    .map(line => line.match(/log_break|TreadLink starting/)?.[0])
    .filter(Boolean);
  assert.deepEqual(breaksAndStarts, ['log_break', 'TreadLink starting']);
}));

test('other text under the same id breaks the log', () => withPage({}, async (page) => {
  page.api.log = [logEntry(6, 'Scan'), logEntry(7, 'Treadmill connected')];
  await page.poll();

  page.api.log = ['Boot 1', 'Boot 2', 'Boot 3', 'Boot 4', 'Boot 5', 'Boot 6', 'TreadLink ready']
    .map((text, index) => logEntry(index + 1, text));
  await page.poll();
  await page.poll();
  await page.flush();

  assert.deepEqual(page.api.logQueries.slice(0, 3), ['/api/log?after=0', '/api/log?after=6', '/api/log?after=0']);
  assert.equal(linesWith(page.api.recorded(), 'log_break').length, 1);
}));

test('an empty log from the start is not a break', () => withPage({}, async (page) => {
  await page.poll();
  await page.poll();
  await page.flush();

  assert.deepEqual(page.api.logQueries, ['/api/log?after=0', '/api/log?after=0']);
  assert.equal(linesWith(page.api.recorded(), 'has_control').length, 2);
  assert.deepEqual(linesWith(page.api.recorded(), 'log_break'), []);
}));

test('skipped entries break the log', () => withPage({}, async (page) => {
  page.api.log = [logEntry(6, 'Scan'), logEntry(7, 'Treadmill connected')];
  await page.poll();

  page.api.log = [logEntry(60, 'Belt started'), logEntry(61, 'Belt stopped')];
  await page.poll();
  await page.flush();

  assert.equal(page.api.logQueries[1], '/api/log?after=6');
  const breakAndEntries = page.api.recorded()
    .map(line => line.match(/log_break|Belt started|Belt stopped/)?.[0])
    .filter(Boolean);
  assert.deepEqual(breakAndEntries, ['log_break', 'Belt started', 'Belt stopped']);
}));

test('status keeps its own time', () => withPage({ startMs: 5000 }, async (page) => {
  page.api.log = [logEntry(7, 'Treadmill connected')];
  page.api.answersAt = { status: 5800, log: 6300 };

  await page.poll();
  await page.flush();

  assert.match(linesWith(page.api.recorded(), 'has_control')[0], /^5800(?![\d.])/);
  assert.match(linesWith(page.api.recorded(), 'Treadmill connected')[0], /^6300(?![\d.])/);
}));

test('the recording is sent every second', () => withPage({ startMs: 500.25 }, async (page) => {
  await page.clock.advance(3000);

  assert.equal(page.api.posts.length, 3);
  for (const post of page.api.posts) {
    assert.match(post.url, SESSION_PATH);
    assert.match(post.lines[0], /^\d+(?![\d.])/);
  }
}));

test('a refused recording is kept and shown', () => withPage({}, async (page) => {
  await page.poll();
  page.api.recordingStatus = 503;
  await page.flush();
  await page.tick();
  assert.ok(page.textOf('state').includes(RECORDING_ERROR), page.textOf('state'));

  page.api.recordingStatus = 204;
  await page.flush();
  await page.tick();

  const [refused, repeated] = page.api.posts;
  assert.equal(refused.lines.length, 1);
  assert.deepEqual(repeated.lines, refused.lines);
  assert.ok(!page.textOf('state').includes('Zapis przebiegu nie działa'), page.textOf('state'));
}));

test('leaving the page sends what is not confirmed', async () => {
  for (const beaconAccepted of [true, false]) {
    await withPage({ beaconAccepted }, async (page) => {
      await page.poll();
      await page.leave();

      assert.equal(page.beacons.length, 1);
      const [beacon] = page.beacons;
      assert.match(beacon.url, SESSION_PATH);
      const sentLines = linesOf(await new Response(beacon.body).text());
      assert.equal(sentLines.length, 1);
      assert.match(sentLines[0], /has_control/);

      await page.flush();
      assert.equal(page.api.posts.length, 1);
      assert.equal(page.api.posts[0].url, beacon.url);
      assert.deepEqual(page.api.posts[0].lines, sentLines);
    });
  }
});

test('screen lock is requested again after return', () => withPage({}, async (page) => {
  assert.equal(page.wakeLock.requests, 1);

  await page.setVisibility('hidden');
  assert.equal(page.wakeLock.requests, 1);

  await page.setVisibility('visible');
  assert.equal(page.wakeLock.requests, 2);
  await page.tick();
  assert.ok(!page.shownText().includes(KEEP_SCREEN_ON), page.shownText());
}));

test('missing screen lock is shown', async () => {
  for (const makeWakeLock of [() => undefined, refusedWakeLock]) {
    await withPage({ makeWakeLock }, async (page) => {
      await page.tick();
      assert.ok(page.shownText().includes(KEEP_SCREEN_ON), page.shownText());
    });
  }
});

test('the last status is described', () => withPage({}, async (page) => {
  page.api.status = () => json(200, { ...BASE_STATUS, belt_stopped: true, speed_kmh: 2.5, distance_m: 120 });
  await page.poll();
  await page.tick();
  for (const text of ['Bieżnia połączona', '2,5 km/h', '120 m', 'pas stoi']) {
    assert.ok(page.textOf('state').includes(text), page.textOf('state'));
  }

  page.api.status = () => json(200, { ...BASE_STATUS, treadmill_connected: false });
  await page.poll();
  await page.tick();
  assert.ok(page.textOf('state').includes('Bieżnia niepołączona'), page.textOf('state'));
  assert.ok(!page.textOf('state').includes('pas stoi'), page.textOf('state'));
}));

test('a failed point stays failed and shows its reason', () => withPage({}, async (page) => {
  const reason = 'Firmware 0.1.23-g1926be3 nie podaje stanu pasa: wgraj 0.1.32 albo nowszy.';
  page.api.status = () => json(200, { ...BASE_STATUS, belt_stopped: undefined, version: '0.1.23-g1926be3' });
  await page.poll();
  await page.tick();
  assert.match(page.rowOfPoint(1), /OBLANY/);
  assert.equal(page.textOf('instruction'), reason);

  page.api.status = () => json(200, BASE_STATUS);
  await page.poll();
  await page.tick();
  assert.match(page.rowOfPoint(1), /OBLANY/);
  assert.equal(page.textOf('instruction'), reason);
}));

test('a poll error disappears after a successful poll', () => withPage({}, async (page) => {
  page.api.status = () => json(502, { msg: 'TreadLink (tread.local) nie odpowiada' });
  await page.poll();
  await page.tick();
  assert.ok(page.textOf('state').includes('nie odpowiada'), page.textOf('state'));

  page.api.status = () => json(200, BASE_STATUS);
  await page.poll();
  await page.tick();
  assert.ok(!page.textOf('state').includes('nie odpowiada'), page.textOf('state'));
}));

test('a poll without an answer in time names the operation', () => withPage({}, async (page) => {
  page.api.status = () => { throw new DOMException('signal timed out', 'TimeoutError'); };
  await page.poll();
  await page.tick();
  await page.flush();

  assert.ok(page.textOf('state').includes('Brak odpowiedzi w 5 s na /api/status'), page.textOf('state'));
  assert.match(linesWith(page.api.recorded(), 'unreachable')[0], /Brak odpowiedzi w 5 s na \/api\/status/);
}));

test('a recording request takes at most 500 lines', () => withPage({}, async (page) => {
  page.api.log = Array.from({ length: 600 }, (_, index) => logEntry(index + 1, 'Scan'));
  await page.poll();
  await page.flush();
  await page.flush();

  // One status and 600 log entries
  assert.deepEqual(page.api.posts.map(post => post.lines.length), [500, 101]);
}));

test('one recording request is sent at a time', () => withPage({}, async (page) => {
  const answer = gate();
  page.api.recordingHeld = answer.opened;
  await page.poll();
  const firstFlush = page.flush();
  await page.poll();
  const secondFlush = page.flush();
  await settle();
  const postsBeforeAnswer = page.api.posts.length;

  answer.open();
  await Promise.all([firstFlush, secondFlush]);
  assert.equal(postsBeforeAnswer, 1);
  await page.flush();
  assert.equal(page.api.posts.length, 2);
}));

test('the next poll starts 500 ms after the end of the previous one', () => withPage({}, async (page) => {
  let statusRequests = 0;
  page.api.status = () => {
    statusRequests++;
    return json(200, BASE_STATUS);
  };
  const answer = gate();
  page.api.logHeld = answer.opened;
  await page.clock.advance(300);
  assert.equal(statusRequests, 1);

  answer.open();
  await settle();
  await page.clock.advance(499);
  assert.equal(statusRequests, 1);

  await page.clock.advance(1);
  assert.equal(statusRequests, 2);
}));

// A point that never ends unless the test gives a verdict, and keeps what it was asked to judge
function capturingStep(verdict = 'pending') {
  const step = { id: 'captured', title: 'Punkt testowy', events: [], now: undefined };
  step.evaluate = (events, now) => {
    step.events = Array.from(events);
    step.now = now;
    return { instruction: '', verdict, reasons: [], warnings: [], measures: [] };
  };
  return step;
}

test('a tick during a poll does not finish a point', () => withPage({}, async (page) => {
  page.replaceSteps([capturingStep('ok')]);
  await page.poll();
  const answer = gate();
  page.api.logHeld = answer.opened;
  const secondPoll = page.poll();
  await page.tick();
  assert.match(page.rowOfPoint(1), /TERAZ/);

  answer.open();
  await secondPoll;
  await page.tick();
  assert.match(page.rowOfPoint(1), /ZALICZONY/);
}));

test('entries older than the trial are recorded but not judged', () => withPage({}, async (page) => {
  const step = capturingStep();
  page.replaceSteps([step]);
  page.api.log = [logEntry(7, 'Old entry')];
  await page.poll();
  page.api.log = [logEntry(7, 'Old entry'), logEntry(8, 'New entry')];
  await page.poll();
  await page.tick();
  await page.flush();

  assert.deepEqual(step.events.filter(event => event.kind === 'log').map(event => event.text), ['New entry']);
  assert.equal(linesWith(page.api.recorded(), 'Old entry').length, 1);
}));

test('an event is judged at the place of its time', () => withPage({ startMs: 100 }, async (page) => {
  const step = capturingStep();
  page.replaceSteps([step]);
  const answer = gate();
  page.api.logHeld = answer.opened;
  const slowPoll = page.poll();
  await settle();

  page.clock.now = 200;
  page.api.status = () => json(502, { msg: 'TreadLink (tread.local) nie odpowiada' });
  await page.poll();
  answer.open();
  await slowPoll;
  page.clock.now = 250;
  await page.tick();

  assert.deepEqual(step.events.map(({ at, kind }) => [at, kind]), [[100, 'status'], [200, 'unreachable']]);
  assert.equal(step.now, 250);
}));

const POWER_CYCLE_LOG = [
  { at: 5000, text: 'Treadmill disconnected' },
  { at: 20000, text: 'Treadmill connected' },
  { at: 21000, text: 'Treadmill in self-test (speed range 0), reconnecting' },
  { at: 24000, text: 'Treadmill disconnected' },
  { at: 26000, text: 'Treadmill connected' },
  { at: 27000, text: 'Treadmill max speed 1600' },
  { at: 28000, text: 'Treadmill control granted [80 00 01]' },
];

function powerCycleStatus(now) {
  const treadmill_connected = now < 5000 || (now >= 20000 && now < 24000) || now >= 26000;
  const has_control = now < 5000 || now >= 28000;
  return { ...BASE_STATUS, treadmill_connected, has_control };
}

// Moves the clock in short steps, so that the page's own polls meet the power cycle as it goes on
async function playPowerCycle({ api, clock }, end) {
  api.status = () => json(200, powerCycleStatus(clock.now));
  while (clock.now < end) {
    await clock.advance(250);
    api.log = POWER_CYCLE_LOG
      .filter(({ at }) => at <= clock.now)
      .map(({ text }, index) => logEntry(index + 1, text));
    // The poll outlasts the settling inside advance(), because the log answer settles too
    await settle();
  }
}

test('tap and answer reach point 2', () => withPage({}, async (page) => {
  await playPowerCycle(page, 1000);
  assert.match(page.rowOfPoint(2), /TERAZ/);

  await playPowerCycle(page, 16000);
  await page.press('tap');
  await playPowerCycle(page, 40000);
  page.type('answer', 'nie');
  await page.press('send-answer');
  await playPowerCycle(page, 41000);

  assert.match(page.rowOfPoint(2), /(?<!NIE)ZALICZONY/);
}));

const SPEED_2_0 = { action: 'set_speed', speed_kmh: 2 };
const SPEED_2_5 = { action: 'set_speed', speed_kmh: 2.5 };
const INCLINE_2 = { action: 'set_incline', incline_pct: 2 };
const STOP = { action: 'stop' };
const NO_FRESH_READING = 'Komenda czeka: brak świeżego odczytu';
const NO_CONTROL = 'Komenda czeka: brak sterowania';
const STOP_REFUSED = 'STOP nie poszedł: HTTP 409: no_control. Zatrzymaj pas z konsoli!';
const UNCONFIRMED = 'Komenda bez potwierdzenia: sprawdź, czy pas stoi.';

const accepted = () => json(200, { status: 'ok' });
const refused = () => json(409, { error: 'no_control', msg: 'Brak sterowania' });
const unreachableTreadLink = () =>
  json(502, { error: 'treadlink_unreachable', msg: 'TreadLink (tread.local) nie odpowiada' });

// The clock moves without the page's timers, so only the polls and ticks of the test happen
async function readStatus(page, at, changes = {}) {
  page.clock.now = at;
  page.api.status = () => json(200, { ...BASE_STATUS, ...changes });
  await page.poll();
  await page.tick();
}

async function tickAt(page, at) {
  page.clock.now = at;
  await page.tick();
}

// Leaves the 2,5 km/h command of point 4 without an answer until the returned function gives one
async function holdSpeedCommand(page) {
  const answer = gate();
  let finish;
  page.api.control = async ({ action }) => {
    if (action === 'stop') return accepted();
    await answer.opened;
    return finish();
  };
  page.keepOnlyPoint(4);
  await readStatus(page, 0, { speed_kmh: 2 });
  await readStatus(page, 3000, { speed_kmh: 2 });
  assert.deepEqual(page.api.commands, [SPEED_2_5]);
  return async (respond) => {
    finish = respond;
    answer.open();
    await settle();
  };
}

test('a due command is posted once', () => withPage({}, async (page) => {
  const answer = gate();
  page.api.control = async () => {
    await answer.opened;
    return accepted();
  };
  page.keepOnlyPoint(3);
  await readStatus(page, 0);
  await readStatus(page, 2500);
  assert.deepEqual(page.api.commands, []);

  await readStatus(page, 10000, { speed_kmh: 1.6 });
  await tickAt(page, 10250);
  await tickAt(page, 10500);
  assert.deepEqual(page.api.commands, [SPEED_2_0]);

  answer.open();
  await settle();
  await tickAt(page, 10750);
  assert.deepEqual(page.api.commands, [SPEED_2_0]);
}));

test('the countdown is shown before the command', () => withPage({}, async (page) => {
  page.keepOnlyPoint(4);
  await readStatus(page, 0, { speed_kmh: 2 });
  await readStatus(page, 1000, { speed_kmh: 2 });

  assert.ok(page.textOf('instruction').includes('Za 2 s: 2,5 km/h'), page.textOf('instruction'));
  assert.deepEqual(page.api.commands, []);
}));

// A point that asks for one command and never ends
function sendingStep(command, dueAt) {
  const evaluate = (events) => {
    const answered = events.some(event => ['command', 'command_failed'].includes(event.kind));
    const judgement = { instruction: '', verdict: 'pending', reasons: [], warnings: [], measures: [] };
    return answered ? judgement : { ...judgement, send: { command, dueAt } };
  };
  return { id: 'sending', title: 'Punkt testowy', evaluate };
}

test('incline and stop have their own names', async () => {
  await withPage({}, async (page) => {
    page.keepOnlyPoint(4);
    await readStatus(page, 0, { speed_kmh: 2 });
    await readStatus(page, 3000, { speed_kmh: 2 });
    await readStatus(page, 4000, { speed_kmh: 2.5 });
    await readStatus(page, 5000, { speed_kmh: 2.5 });
    assert.ok(page.textOf('instruction').includes('Za 2 s: nachylenie 2%'), page.textOf('instruction'));

    await readStatus(page, 7000, { speed_kmh: 2.5 });
    assert.deepEqual(page.api.commands, [SPEED_2_5, INCLINE_2]);
  });

  await withPage({}, async (page) => {
    page.api.control = refused;
    page.replaceSteps([sendingStep(STOP, 3000)]);
    await readStatus(page, 1000, { speed_kmh: 2 });
    assert.ok(page.textOf('instruction').includes('Za 2 s: Stop'), page.textOf('instruction'));

    await readStatus(page, 3000, { speed_kmh: 2 });
    await page.flush();
    assert.deepEqual(page.api.commands, [STOP]);
    const [failure] = linesWith(page.api.recorded(), 'command_failed');
    assert.ok(failure, 'no command_failed event');
    assert.ok(failure.includes('"command":{"action":"stop"}'), failure);
    assert.ok(failure.includes('HTTP 409: no_control'), failure);
  });
});

test('no command goes out on stale data', () => withPage({}, async (page) => {
  page.keepOnlyPoint(4);
  await readStatus(page, 0, { speed_kmh: 2 });
  await readStatus(page, 900, { speed_kmh: 2 });
  await tickAt(page, 3000);
  assert.deepEqual(page.api.commands, []);
  assert.ok(page.textOf('state').includes(NO_FRESH_READING), page.textOf('state'));

  await readStatus(page, 3100, { speed_kmh: 2 });
  await tickAt(page, 3350);
  assert.deepEqual(page.api.commands, [SPEED_2_5]);
  assert.ok(!page.textOf('state').includes('Komenda czeka'), page.textOf('state'));
}));

test('no command goes out without connection, control or a moving belt', async () => {
  const countDown = async (page) => {
    page.keepOnlyPoint(4);
    await readStatus(page, 0, { speed_kmh: 2 });
    await readStatus(page, 1500, { speed_kmh: 2 });
  };

  for (const changes of [{ speed_kmh: 2, treadmill_connected: false }, { speed_kmh: 0 }]) {
    await withPage({}, async (page) => {
      await countDown(page);
      await readStatus(page, 2000, changes);
      await tickAt(page, 3000);
      assert.deepEqual(page.api.commands, []);
      assert.match(page.rowOfPoint(1), /OBLANY/);
    });
  }

  await withPage({}, async (page) => {
    await countDown(page);
    await readStatus(page, 2000, { speed_kmh: 2, has_control: false });
    await tickAt(page, 3000);
    assert.deepEqual(page.api.commands, []);
    assert.ok(page.textOf('state').includes(NO_CONTROL), page.textOf('state'));
  });

  await withPage({}, async (page) => {
    await countDown(page);
    page.clock.now = 2000;
    page.api.status = unreachableTreadLink;
    await page.poll();
    await tickAt(page, 3000);
    assert.deepEqual(page.api.commands, []);
    assert.ok(page.textOf('state').includes(NO_FRESH_READING), page.textOf('state'));
  });
});

test('STOP during a command is repeated after its answer', async () => {
  const endings = [
    { respond: accepted, unconfirmed: false },
    { respond: unreachableTreadLink, unconfirmed: true },
    { respond: () => { throw new TypeError('fetch failed'); }, unconfirmed: true },
  ];
  for (const { respond, unconfirmed } of endings) {
    await withPage({}, async (page) => {
      const answerSpeed = await holdSpeedCommand(page);
      await page.press('stop');
      assert.deepEqual(page.api.commands, [SPEED_2_5, STOP]);

      await answerSpeed(respond);
      assert.deepEqual(page.api.commands, [SPEED_2_5, STOP, STOP]);

      await readStatus(page, 3500, { speed_kmh: 2.5 });
      await readStatus(page, 8000, { speed_kmh: 2.5 });
      assert.deepEqual(page.api.commands, [SPEED_2_5, STOP, STOP]);
      assert.equal(page.visibleTextOf('stop-warning').includes(UNCONFIRMED), unconfirmed);
    });
  }
});

test('STOP in point 2 holds the trial', () => withPage({}, async (page) => {
  const startBeltAt = async (at) => {
    await readStatus(page, at);
    await readStatus(page, at + 2500);
    await readStatus(page, at + 3000, { speed_kmh: 1.6 });
  };
  await readStatus(page, 0);
  await readStatus(page, 500);
  assert.match(page.rowOfPoint(2), /TERAZ/);

  await page.press('stop');
  await startBeltAt(1000);
  await readStatus(page, 10000, { speed_kmh: 1.6 });
  assert.match(page.rowOfPoint(2), /OBLANY/);
  assert.deepEqual(page.api.commands, [STOP]);

  await page.press('next');
  await startBeltAt(11000);
  assert.deepEqual(page.api.commands, [STOP, SPEED_2_0]);
}));

test('STOP after the last point still posts stop', () => withPage({}, async (page) => {
  page.replaceSteps([capturingStep('ok'), capturingStep('ok')]);
  await readStatus(page, 0);
  await readStatus(page, 500);
  assert.match(page.rowOfPoint(2), /ZALICZONY/);

  await page.press('stop');
  await readStatus(page, 1000);

  assert.deepEqual(page.api.commands, [STOP]);
  assert.match(page.rowOfPoint(1), /ZALICZONY/);
  assert.match(page.rowOfPoint(2), /ZALICZONY/);
}));

test('STOP posts stop at once and fails the point', () => withPage({}, async (page) => {
  page.keepOnlyPoint(4);
  await readStatus(page, 0, { speed_kmh: 2 });

  await page.press('stop');
  assert.deepEqual(page.api.commands, [STOP]);

  await readStatus(page, 500, { speed_kmh: 2 });
  assert.match(page.rowOfPoint(1), /OBLANY/);
}));

test('a refused STOP is shown', () => withPage({}, async (page) => {
  page.api.control = refused;
  await page.press('stop');
  await page.tick();

  assert.ok(page.visibleTextOf('stop-warning').includes(STOP_REFUSED), page.visibleTextOf('stop-warning'));
}));

async function refuseStop(page) {
  page.api.control = refused;
  page.keepOnlyPoint(4);
  await readStatus(page, 0, { speed_kmh: 2 });
  await page.press('stop');
}

async function loseSpeedAnswer(page) {
  const answerSpeed = await holdSpeedCommand(page);
  await page.press('stop');
  await answerSpeed(unreachableTreadLink);
}

test('the STOP warning stays while the belt moves', async () => {
  const stillUnsure = [
    { speed_kmh: 2 },
    { treadmill_connected: false, has_control: false },
    { has_control: false },
    { has_control: true },
  ];
  const removals = [
    page => readStatus(page, 7000, { belt_stopped: true }),
    page => page.press('stop-warning'),
  ];
  for (const [cause, warning] of [[refuseStop, STOP_REFUSED], [loseSpeedAnswer, UNCONFIRMED]]) {
    for (const remove of removals) {
      await withPage({}, async (page) => {
        await cause(page);
        await tickAt(page, 4000);
        assert.ok(page.visibleTextOf('stop-warning').includes(warning), 'the warning is missing');

        for (const [index, changes] of stillUnsure.entries()) {
          await readStatus(page, 4500 + index * 500, changes);
          assert.ok(page.visibleTextOf('stop-warning').includes(warning), `gone after ${JSON.stringify(changes)}`);
        }

        await remove(page);
        await page.tick();
        assert.ok(!page.visibleTextOf('stop-warning').includes(warning), 'the warning is still shown');
      });
    }
  }
});

test('next leaves a failed point', () => withPage({}, async (page) => {
  await readStatus(page, 0, { belt_stopped: undefined, version: '0.1.23-g1926be3' });
  assert.match(page.rowOfPoint(1), /OBLANY/);

  await page.press('next');
  await page.tick();

  assert.match(page.rowOfPoint(2), /TERAZ/);
}));

test('tapping a finished point repeats it', () => withPage({}, async (page) => {
  await readStatus(page, 0);
  page.answerConfirm(false);
  await page.pressRow(1);
  await page.tick();
  assert.match(page.rowOfPoint(1), /ZALICZONY/);
  assert.match(page.rowOfPoint(2), /TERAZ/);

  page.answerConfirm(true);
  await page.pressRow(1);
  await page.tick();
  assert.match(page.rowOfPoint(1), /TERAZ/);
}));

const appendLog = (api, text) => api.log.push(logEntry(api.log.length + 1, text));

async function readStatusAndEntry(page, at, changes, text) {
  appendLog(page.api, text);
  await readStatus(page, at, changes);
}

async function savedReport(page) {
  await page.press('save-report');
  return page.textOf('report');
}

function assertContains(text, fragments) {
  for (const fragment of fragments) assert.ok(text.includes(fragment), `no "${fragment}" in:\n${text}`);
}

test('the excerpt of point 2 keeps both ends', () => withPage({}, async (page) => {
  page.keepOnlyPoint(2);
  await readStatus(page, 0);
  await readStatusAndEntry(page, 5000, { treadmill_connected: false, has_control: false }, 'Treadmill disconnected');
  await readStatusAndEntry(page, 20000, { has_control: false }, 'Treadmill connected');
  await readStatusAndEntry(page, 21000, { has_control: false },
    'Treadmill in self-test (speed range 0), reconnecting');
  await readStatusAndEntry(page, 22000, { has_control: false }, 'Treadmill max speed 1600');
  await readStatusAndEntry(page, 23000, {}, 'Treadmill control granted [80 00 01]');
  page.type('answer', 'nie');
  await page.press('send-answer');
  await readStatus(page, 24000);
  assert.match(page.rowOfPoint(1), /ZALICZONY/);

  assertContains(await savedReport(page), [
    'Dziennik od pierwszego połączenia:',
    '+0,0 s I Treadmill connected',
    'Treadmill control granted [80 00 01]',
  ]);
}));

test('an excerpt counts from the stop', () => withPage({}, async (page) => {
  page.keepOnlyPoint(7);
  await readStatus(page, 0, { speed_kmh: 1.6 });
  await readStatus(page, 3000, { speed_kmh: 1.6 });
  await readStatusAndEntry(page, 4000, { speed_kmh: 1.6 }, 'Treadmill stop');
  await readStatus(page, 8000, { belt_stopped: true });
  await readStatus(page, 20000);
  await readStatus(page, 30000, { speed_kmh: 1.6 });
  assert.deepEqual(page.api.commands, [STOP, SPEED_2_0]);

  page.api.answersAt = { status: 31000, log: 31300 };
  await readStatusAndEntry(page, 31000, { speed_kmh: 2 }, 'Treadmill max speed 1600');
  assert.match(page.rowOfPoint(1), /ZALICZONY/);

  assertContains(await savedReport(page),
    ['Dziennik od Stop:', '+1,0 s I Treadmill stop', 'Treadmill max speed 1600']);
}));

// A treadmill whose state the test changes; its time and distance grow by 1 a second while it counts
function fakeTreadmill({ api, clock }) {
  const state = { ...BASE_STATUS, garmin_connected: true };
  let counted = 0;
  let countingSince;
  const readCounter = () =>
    counted + (countingSince === undefined ? 0 : Math.floor((clock.now - countingSince) / 1000));
  api.status = () => json(200, { ...state, elapsed_s: readCounter(), distance_m: readCounter() });
  return {
    change: changes => Object.assign(state, changes),
    log: text => appendLog(api, text),
    startCounter: () => { countingSince = clock.now; },
    stopCounter: () => {
      counted = readCounter();
      countingSince = undefined;
    },
  };
}

// Short steps, so that the page's own polls and ticks meet every change of the treadmill
async function letPass({ clock }, seconds) {
  for (let step = 0; step < seconds * 4; step++) {
    await clock.advance(250);
    // The poll outlasts the settling inside advance(), because the log answer settles too
    await settle();
  }
}

async function waitForCommand(page, expected) {
  const sentBefore = page.api.commands.length;
  for (let second = 0; second < 10 && page.api.commands.length === sentBefore; second += 0.25) {
    await letPass(page, 0.25);
  }
  assert.deepEqual(page.api.commands.slice(sentBefore), [expected]);
}

async function tapWhenOffered(page, label) {
  assert.equal(page.visibleTextOf('tap'), label);
  await page.press('tap');
}

async function giveAnswer(page, question, text) {
  assert.equal(page.visibleTextOf('question'), question);
  page.type('answer', text);
  await page.press('send-answer');
}

async function playPowerOn(page, treadmill) {
  await letPass(page, 2);
  treadmill.change({ treadmill_connected: false, has_control: false });
  treadmill.log('Treadmill disconnected');
  await letPass(page, 11);
  await tapWhenOffered(page, 'Włączam');
  await letPass(page, 4);
  treadmill.change({ treadmill_connected: true });
  treadmill.log('Treadmill connected');
  await letPass(page, 1);
  treadmill.log('Treadmill in self-test (speed range 0), reconnecting');
  await letPass(page, 1);
  treadmill.log('Treadmill max speed 1600');
  await letPass(page, 1);
  treadmill.change({ has_control: true });
  treadmill.log('Treadmill control granted [80 00 01]');
  await letPass(page, 2);
  await giveAnswer(page, 'Czy bieżnia zachowywała się inaczej niż zwykle?', 'nie');
}

function startBelt(treadmill) {
  treadmill.change({ speed_kmh: 1.6 });
  treadmill.startCounter();
}

async function obeyCommand(page, treadmill, { command, changes }) {
  await waitForCommand(page, command);
  await letPass(page, 1);
  treadmill.change(changes);
}

async function playCommandsAndConsoleStop(page, treadmill) {
  await letPass(page, 10);
  startBelt(treadmill);
  await obeyCommand(page, treadmill, { command: SPEED_2_0, changes: { speed_kmh: 2 } });
  await obeyCommand(page, treadmill, { command: SPEED_2_5, changes: { speed_kmh: 2.5 } });
  await obeyCommand(page, treadmill, { command: INCLINE_2, changes: { incline_pct: 2 } });
  await letPass(page, 2);
  await tapWhenOffered(page, 'Stop wciśnięty');
  await letPass(page, 2);
  treadmill.stopCounter();
  await letPass(page, 3);
  treadmill.change({ speed_kmh: 0, belt_stopped: true });
}

async function playRestartAndPageStop(page, treadmill) {
  await letPass(page, 12);
  treadmill.change({ belt_stopped: false });
  await letPass(page, 8);
  startBelt(treadmill);
  await waitForCommand(page, STOP);
  await letPass(page, 5);
  treadmill.change({ speed_kmh: 0, belt_stopped: true });
  treadmill.stopCounter();
  await letPass(page, 5);
  treadmill.change({ belt_stopped: false });
  await letPass(page, 8);
  startBelt(treadmill);
  await obeyCommand(page, treadmill, { command: SPEED_2_0, changes: { speed_kmh: 2 } });
}

async function playPauseAndWatch(page, treadmill) {
  await letPass(page, 2);
  await tapWhenOffered(page, 'Pauza wciśnięta');
  await letPass(page, 5);
  treadmill.change({ speed_kmh: 0, belt_stopped: true });
  treadmill.stopCounter();
  await letPass(page, 2);
  await tapWhenOffered(page, 'Finish wybrany');
  await letPass(page, 2);
  await giveAnswer(page, 'Co pokazuje zegarek?', '2,0 km/h');
  await letPass(page, 1);
}

test('a whole trial on a fake device ends with a saved report', () => withPage({}, async (page) => {
  const treadmill = fakeTreadmill(page);

  await playPowerOn(page, treadmill);
  await playCommandsAndConsoleStop(page, treadmill);
  await playRestartAndPageStop(page, treadmill);
  await playPauseAndWatch(page, treadmill);

  const reports = page.api.posts.filter(post => post.url.endsWith('-raport'));
  assert.equal(reports.length, 1);
  assertContains(reports[0].body, [
    'Zaliczone: 7, oblane: 0, zanotowane: 2, niewykonane: 0',
    '\n1. Firmware i połączenie: ZALICZONY\n',
  ]);
  // The recording may end the text with a line break
  assert.equal(page.textOf('report').trimEnd(), reports[0].body.trimEnd());
}));

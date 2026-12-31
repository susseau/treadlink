// Proves the plan screen of the tablet page in components/web_server/web/tablet without a connected treadmill:
// the locked start, the search that connects the saved or the only treadmill, the reasons why it failed,
// and the time for which connecting locks the search, in a headless Chrome with a substituted device and
// Garmin service. The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_treadmill_search.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { pageSetup, refusal, withTabletPage } from './tablet_harness.mjs';

const MISSING = {
  wifi_state: 'connected',
  treadmill_connected: false,
  reconnecting: false,
  garmin_connected: true,
  hr_bpm: 142,
  speed_kmh: 0,
  incline_pct: 0,
  belt_stopped: true,
  workout: { state: 'idle', name: null, duration_s: null },
};
const RECONNECTING = { ...MISSING, reconnecting: true };
const CONNECTED = { ...MISSING, treadmill_connected: true };
const RUNNING = {
  ...MISSING,
  workout: {
    state: 'running',
    name: 'Spokojny bieg',
    remaining_s: 1200,
    duration_s: 1800,
    distance_m: 1500,
    step_remaining_s: 1200,
  },
};
const RUNNING_RECONNECTING = { ...RUNNING, reconnecting: true };
const PLAN = {
  name: 'Spokojny bieg',
  date: '2026-12-31',
  steps: [{ kind: 'interval', hr_low: 115, hr_high: 138, duration_s: 1800 }],
};
const MINE = { addr: 'AA:BB:CC:DD:EE:01', addr_type: 1, name: 'Moja bieżnia', rssi: -70 };
const OTHER = { addr: 'AA:BB:CC:DD:EE:02', addr_type: 0, name: 'Obca bieżnia', rssi: -50 };
const MINE_SAVED = configWith('AA:BB:CC:DD:EE:01');
const NONE_SAVED = configWith('');
const CONNECTING_FAILED = 'Nie udało się połączyć z bieżnią';
// --muted of the light theme, #536166
const MUTED = 'rgb(83, 97, 102)';

test('bez bieżni nie da się zacząć', async () => {
  const { screen, searchButton, startButton, limitColors } = await openFetchedPlan([MISSING], (page) => ({
    screen: page.window.readScreen(),
    searchButton: page.window.readButtonBox('Szukaj bieżni'),
    startButton: page.window.readButtonBox('Rozpocznij'),
    limitColors: page.window.readLimitColors(),
  }));
  assertButton(screen, { label: 'Szukaj bieżni', isDisabled: false });
  assertButton(screen, { label: 'Rozpocznij', isDisabled: true });
  assertBox(searchButton, { x: 212, y: 528, width: 294, height: 96 }, 'Szukaj bieżni');
  assertBox(startButton, { x: 518, y: 528, width: 294, height: 96 }, 'Rozpocznij');
  assert.deepEqual(limitColors, { 'Limit tętna': MUTED, 'Limit prędkości': MUTED });
});

test('zapisana bieżnia łączy się od razu', async () => {
  const result = await openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.window.waitForAnswer(page.scanResultsRequests, 1);
    await page.wait(100);
    const connectionsAfterFirstRead = page.connectRequests.length;
    await page.window.waitForAnswer(page.scanResultsRequests, 2);
    // Longer than the pause before another reading of the results
    await page.wait(2500);
    return {
      connectionsAfterFirstRead,
      bodies: page.connectRequests.map(({ body }) => JSON.parse(body)),
      reads: page.scanResultsRequests.length,
    };
  }, { configReplies: [MINE_SAVED], scanResultsReplies: [[], [OTHER, MINE]] });
  assert.deepEqual(result, {
    connectionsAfterFirstRead: 0,
    bodies: [{ addr: 'AA:BB:CC:DD:EE:01', addr_type: 1, name: 'Moja bieżnia' }],
    reads: 2,
  });
});

test('jedyna znaleziona łączy się po całym skanie', async () => {
  const result = await openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.window.waitForAnswer(page.scanResultsRequests, 5);
    await page.wait(100);
    const connectionsAfterFifthRead = page.connectRequests.length;
    await page.window.waitForAnswer(page.scanResultsRequests, 6);
    await page.wait(100);
    return {
      connectionsAfterFifthRead,
      bodies: page.connectRequests.map(({ body }) => JSON.parse(body)),
      delay: page.connectRequests[0]?.startedAt - page.scanRequests[0].startedAt,
    };
  }, { scanResultsReplies: [[OTHER]] });
  assert.equal(result.connectionsAfterFifthRead, 0);
  assert.deepEqual(result.bodies, [{ addr: 'AA:BB:CC:DD:EE:02', addr_type: 0, name: 'Obca bieżnia' }]);
  // Each answer takes a moment too
  assert.ok(Math.abs(result.delay - 12_000) <= 200, `connected ${result.delay} ms after the scan`);
});

test('kilka obcych bieżni odsyła do panelu', async () => {
  const { screen, connections } = await finishedSearch({ scanResultsReplies: [[MINE, OTHER]] });
  assert.equal(connections, 0);
  assert.deepEqual(screen.problems, ['Znaleziono kilka bieżni. Wybierz swoją w starym panelu.']);
});

test('brak bieżni mówi o tym', async () => {
  const { screen } = await finishedSearch({ scanResultsReplies: [[]] });
  assert.deepEqual(screen.problems, ['Nie znaleziono bieżni. Sprawdź, czy jest włączona.']);
  assertButton(screen, { label: 'Szukaj bieżni', isDisabled: false });
});

test('nieudane szukanie i łączenie mówią o tym', async () => {
  const failedScan = await finishedSearch({ scanReplies: ['offline'] });
  assert.deepEqual(failedScan.screen.problems, [CONNECTING_FAILED]);

  const failedConnection = await finishedSearch({
    configReplies: [MINE_SAVED],
    scanResultsReplies: [[MINE]],
    connectReplies: [refusal(500, { error: 'connect_failed' })],
  });
  assert.equal(failedConnection.connections, 1);
  assert.deepEqual(failedConnection.screen.problems, [CONNECTING_FAILED]);
});

test('błąd ostatniego odczytu nie łączy z obcą bieżnią', async () => {
  const { screen, connections, reads } = await finishedSearch({
    scanResultsReplies: [[OTHER], [OTHER], [OTHER], [OTHER], [OTHER], 'offline'],
  });
  assert.equal(reads, 6);
  assert.equal(connections, 0);
  assert.deepEqual(screen.problems, [CONNECTING_FAILED]);
  assertButton(screen, { label: 'Szukaj bieżni', isDisabled: false });
});

test('bez ustawień urządzenia nie ma szukania', async () => {
  // The first answer is for fetching the plan, which needs the address of the Garmin service
  const { screen, scans, connections } = await finishedSearch({ configReplies: [NONE_SAVED, 'offline'] });
  assert.equal(scans, 0);
  assert.equal(connections, 0);
  assert.deepEqual(screen.problems, [CONNECTING_FAILED]);
  assertButton(screen, { label: 'Szukaj bieżni', isDisabled: false });
});

test('bieżnia, która milczy, oddaje przycisk', async () => {
  // The connection is sent about 2.4 s after the first status, so between the third and the fourth one
  const replies = [MISSING, MISSING, MISSING, RECONNECTING];
  const { beforeLimit, afterLimit, scans } = await openFetchedPlan(replies, async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.window.waitForRequest(page.connectRequests, 1);
    await page.wait(14_800);
    const lockedScreen = page.window.readScreen();
    await page.wait(500);
    const unlockedScreen = page.window.readScreen();
    page.window.tapButton('Szukaj bieżni');
    await page.wait(200);
    return { beforeLimit: lockedScreen, afterLimit: unlockedScreen, scans: page.scanRequests.length };
  }, { configReplies: [MINE_SAVED], scanResultsReplies: [[MINE]] });
  assertButton(beforeLimit, { label: 'Łączenie…', isDisabled: true });
  assert.deepEqual(beforeLimit.problems, []);
  assertButton(afterLimit, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(afterLimit.problems, [CONNECTING_FAILED]);
  assert.equal(scans, 2);
});

test('nowe szukanie usuwa komunikat poprzedniego', async () => {
  const { failed, searching } = await openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.wait(200);
    const screen = page.window.readScreen();
    page.window.tapButton('Szukaj bieżni');
    await page.wait(200);
    return { failed: screen, searching: page.window.readScreen() };
  }, { scanReplies: ['offline', {}] });
  assert.deepEqual(failed.problems, [CONNECTING_FAILED]);
  assertButton(searching, { label: 'Szukanie…', isDisabled: true });
  assert.deepEqual(searching.problems, []);
});

test('połączenie bez odpowiedzi to już łączenie', async () => {
  const { sent, afterTimeout } = await openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.window.waitForRequest(page.connectRequests, 1);
    await page.wait(10);
    const screen = page.window.readScreen();
    // The page gives up on the hanging request after 3 s
    await page.wait(3200);
    return { sent: screen, afterTimeout: page.window.readScreen() };
  }, { configReplies: [MINE_SAVED], scanResultsReplies: [[MINE]], connectReplies: ['hang'] });
  assertButton(sent, { label: 'Łączenie…', isDisabled: true });
  assert.deepEqual(afterTimeout.problems, [CONNECTING_FAILED]);
  assertButton(afterTimeout, { label: 'Szukaj bieżni', isDisabled: false });
});

test('w trakcie szukania przycisk jest nieaktywny', async () => {
  const { searching, connecting, scans } = await openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    // Shorter than the answer with the saved treadmill takes
    await page.wait(10);
    page.window.tapButton('Szukanie…');
    await page.wait(200);
    const screen = page.window.readScreen();
    await page.window.waitForRequest(page.connectRequests, 1);
    await page.wait(100);
    return {
      searching: screen,
      connecting: page.window.readScreen(),
      scans: page.scanRequests.length,
    };
  }, { configReplies: [MINE_SAVED], scanResultsReplies: [[MINE]] });
  assertButton(searching, { label: 'Szukanie…', isDisabled: true });
  assert.equal(scans, 1);
  assertButton(connecting, { label: 'Łączenie…', isDisabled: true });
});

test('czekanie na pas ma tylko Anuluj', async () => {
  for (const idleStatus of [CONNECTED, MISSING]) {
    const armedStatus = {
      ...idleStatus,
      workout: { state: 'armed', name: 'Spokojny bieg', duration_s: 1800 },
    };
    const screen = await openFetchedPlan([idleStatus, armedStatus], async (page) => {
      await page.reply(2);
      return page.window.readScreen();
    });
    const message = `treadmill_connected: ${idleStatus.treadmill_connected}`;
    assert.deepEqual(screen.buttons, [{ label: 'Anuluj', isDisabled: false }], message);
  }
});

test('wynik szukania nie zastępuje instrukcji o pasie', async () => {
  const armedStatus = { ...MISSING, workout: { state: 'armed', name: 'Spokojny bieg', duration_s: 1800 } };
  const { screen, reads } = await finishedSearch({
    replies: [MISSING, armedStatus],
    scanResultsReplies: [[]],
  });
  assert.equal(reads, 6);
  assert.deepEqual(screen.problems, []);
  assert.ok(screen.paragraphs.includes('Uruchom pas na bieżni'), `paragraphs: ${screen.paragraphs}`);
});

test('samoczynne łączenie blokuje szukanie najwyżej 15 s', async () => {
  const { atStart, beforeLimit, afterLimit } = await openFetchedPlan([RECONNECTING], async (page) => {
    const waitSinceFirstStatus = (milliseconds) =>
      page.wait(page.requests[0].endedAt + milliseconds - Date.now());
    const firstScreen = page.window.readScreen();
    await waitSinceFirstStatus(14_800);
    const lockedScreen = page.window.readScreen();
    await waitSinceFirstStatus(15_300);
    return { atStart: firstScreen, beforeLimit: lockedScreen, afterLimit: page.window.readScreen() };
  });
  assertButton(atStart, { label: 'Łączenie…', isDisabled: true });
  assertButton(beforeLimit, { label: 'Łączenie…', isDisabled: true });
  assertButton(afterLimit, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(afterLimit.problems, []);
});

test('limit samoczynnego łączenia mija także w trakcie treningu', async () => {
  // Statuses come about every second, so the workout lasts longer than the 15 s limit
  const replies = [MISSING, ...Array(17).fill(RUNNING_RECONNECTING), RECONNECTING];
  const { workoutButtons, screen } = await openFetchedPlan(replies, async (page) => {
    await page.reply(18);
    const workoutScreen = page.window.readScreen();
    await page.reply(19);
    return { workoutButtons: workoutScreen.buttons, screen: page.window.readScreen() };
  });
  assert.ok(!workoutButtons.some(({ label }) => label === 'Rozpocznij'), 'the workout has the plan screen');
  assertButton(screen, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(screen.problems, []);
});

test('po krótkim treningu samoczynne łączenie blokuje szukanie tylko przez resztę 15 s', async () => {
  const replies = [MISSING, ...Array(5).fill(RUNNING_RECONNECTING), RECONNECTING];
  const { beforeLimit, afterLimit } = await openFetchedPlan(replies, async (page) => {
    await page.reply(2);
    const waitSinceReconnecting = (milliseconds) =>
      page.wait(page.requests[1].endedAt + milliseconds - Date.now());
    await waitSinceReconnecting(14_800);
    const lockedScreen = page.window.readScreen();
    await waitSinceReconnecting(15_300);
    return { beforeLimit: lockedScreen, afterLimit: page.window.readScreen() };
  });
  assertButton(beforeLimit, { label: 'Łączenie…', isDisabled: true });
  assertButton(afterLimit, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(afterLimit.problems, []);
});

test('trening nie wydłuża łączenia zaczętego przyciskiem', async () => {
  // The connection is sent about 2.4 s after the first status, so between the third and the fourth one
  const replies = [MISSING, MISSING, MISSING, ...Array(3).fill(RUNNING_RECONNECTING), RECONNECTING];
  const { beforeLimit, afterLimit } = await openFetchedPlan(replies, async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.window.waitForRequest(page.connectRequests, 1);
    await page.wait(14_800);
    const lockedScreen = page.window.readScreen();
    await page.wait(500);
    return { beforeLimit: lockedScreen, afterLimit: page.window.readScreen() };
  }, { configReplies: [MINE_SAVED], scanResultsReplies: [[MINE]] });
  assertButton(beforeLimit, { label: 'Łączenie…', isDisabled: true });
  assertButton(afterLimit, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(afterLimit.problems, [CONNECTING_FAILED]);
});

test('trening rozpoczęty w trakcie szukania kończy je bez łączenia', async () => {
  const { screen, scans, connections } = await finishedSearch({
    replies: [MISSING, RUNNING, MISSING],
    scanResultsReplies: [[OTHER]],
  });
  assert.equal(scans, 1);
  assert.equal(connections, 0);
  assertButton(screen, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(screen.problems, []);
});

test('koniec samoczynnego łączenia oddaje przycisk', async () => {
  const { during, after } = await openFetchedPlan([RECONNECTING, MISSING], async (page) => {
    const screen = page.window.readScreen();
    await page.reply(2);
    return { during: screen, after: page.window.readScreen() };
  });
  assertButton(during, { label: 'Łączenie…', isDisabled: true });
  assertButton(after, { label: 'Szukaj bieżni', isDisabled: false });
  assert.deepEqual(after.problems, []);
});

test('kolejne samoczynne łączenie znowu blokuje szukanie', async () => {
  const replies = [RECONNECTING, MISSING, RECONNECTING];
  const { first, between, second } = await openFetchedPlan(replies, async (page) => {
    const firstScreen = page.window.readScreen();
    await page.reply(2);
    const missingScreen = page.window.readScreen();
    await page.reply(3);
    return { first: firstScreen, between: missingScreen, second: page.window.readScreen() };
  });
  assertButton(first, { label: 'Łączenie…', isDisabled: true });
  assertButton(between, { label: 'Szukaj bieżni', isDisabled: false });
  assertButton(second, { label: 'Łączenie…', isDisabled: true });
});

test('połączona bieżnia przywraca Rozpocznij', async () => {
  const { failed, connected, startButton } = await openFetchedPlan([MISSING, CONNECTED], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.wait(200);
    const screen = page.window.readScreen();
    await page.reply(2);
    return {
      failed: screen,
      connected: page.window.readScreen(),
      startButton: page.window.readButtonBox('Rozpocznij'),
    };
  }, { scanReplies: ['offline'] });
  assert.deepEqual(failed.problems, [CONNECTING_FAILED]);
  assertButton(connected, { label: 'Rozpocznij', isDisabled: false });
  assertBox(startButton, { x: 212, y: 528, width: 600, height: 96 }, 'Rozpocznij');
  assert.deepEqual(connected.problems, []);
});

test('po udanym łączeniu limit 15 s nic nie zgłasza', async () => {
  // The connection is sent about 2.4 s after the first status, so between the third and the fourth one
  const replies = [MISSING, MISSING, MISSING, CONNECTED];
  const { connecting, afterLimit } = await openFetchedPlan(replies, async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.window.waitForRequest(page.connectRequests, 1);
    await page.wait(100);
    const screen = page.window.readScreen();
    await page.wait(15_300);
    return { connecting: screen, afterLimit: page.window.readScreen() };
  }, { configReplies: [MINE_SAVED], scanResultsReplies: [[MINE]] });
  assertButton(connecting, { label: 'Łączenie…', isDisabled: true });
  assertButton(afterLimit, { label: 'Rozpocznij', isDisabled: false });
  assert.deepEqual(afterLimit.problems, []);
});

test('bieżnia połączona w trakcie szukania kończy je bez łączenia z obcą', async () => {
  const { screen, scans, connections } = await finishedSearch({
    replies: [MISSING, CONNECTED],
    scanResultsReplies: [[OTHER]],
  });
  assert.equal(scans, 1);
  assert.equal(connections, 0);
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
  assert.deepEqual(screen.problems, []);
});

test('połączenie bieżni zostawia powód odmowy startu', async () => {
  const problems = await openFetchedPlan([CONNECTED, MISSING, CONNECTED], async (page) => {
    page.window.tapButton('Rozpocznij');
    await page.reply(3);
    return page.window.readScreen().problems;
  }, { startReplies: [refusal(409, { error: 'no_control' })] });
  assert.deepEqual(problems, ['Brak sterowania bieżnią']);
});

test('odmowa skanu przy połączonej bieżni to nie błąd', async () => {
  const { screen, reads } = await openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    // Longer than the pause before the first reading of the results
    await page.wait(2500);
    return { screen: page.window.readScreen(), reads: page.scanResultsRequests.length };
  }, { scanReplies: [refusal(409, { error: 'treadmill_connected' })] });
  assertButton(screen, { label: 'Łączenie…', isDisabled: true });
  assert.deepEqual(screen.problems, []);
  assert.equal(reads, 0);
});

function configWith(treadmill_addr) {
  return { garmin_url: 'http://garmin.test', hr_max_bpm: 175, speed_max_kmh: 11, treadmill_addr };
}

// Taps the search and reads the screen after the last reading of the results, which comes 12 s after the
// scan, but before the 15 s limit of connecting
function finishedSearch(options) {
  return openFetchedPlan([MISSING], async (page) => {
    page.window.tapButton('Szukaj bieżni');
    await page.wait(12_700);
    return {
      screen: page.window.readScreen(),
      scans: page.scanRequests.length,
      reads: page.scanResultsRequests.length,
      connections: page.connectRequests.length,
    };
  }, options);
}

// Runs runScenario(page) after the first status, with the plan already fetched
function openFetchedPlan(replies, runScenario, options = {}) {
  const helpers = [findButton, visibleInMain, boxOf, shownText];
  const beforeLoad = pageSetup(helpers, [installScreenReaders, installButtonControl, installRequestWaits]);
  const pageOptions = {
    replies,
    configReplies: [NONE_SAVED],
    todayReplies: [PLAN],
    scanReplies: [{}],
    scanResultsReplies: [[]],
    connectReplies: [{}],
    beforeLoad,
  };
  // The scenario goes into the page as source code, so its beginning is joined to it as text
  const scenario = `async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return (${runScenario})(page);
  }`;
  return withTabletPage({ ...pageOptions, ...options }, scenario);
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
// installers put the readers, the control and the waits on the window.

function installScreenReaders() {
  window.readScreen = () => ({
    // An alert can stay in the page without a text, and then it shows no problem
    problems: visibleInMain('[role="alert"]').map(shownText).filter((text) => text !== ''),
    buttons: visibleInMain('button')
      .map((button) => ({ label: shownText(button), isDisabled: button.disabled })),
    paragraphs: visibleInMain('p').map(shownText),
  });

  window.readButtonBox = (label) => boxOf(findButton(label));

  window.readLimitColors = () => Object.fromEntries(
    visibleInMain('[role="group"][aria-label^="Limit "]').map((limit) => {
      const value = limit.querySelector('.corner-value');
      if (!value) throw new Error('A limit has no .corner-value');
      return [limit.getAttribute('aria-label'), getComputedStyle(value).color];
    }),
  );
}

function installButtonControl() {
  // A disabled button ignores click(), just as it ignores a touch
  window.tapButton = (label) => findButton(label).click();
}

function installRequestWaits() {
  const CHECK_PAUSE_MS = 10;
  const waitUntil = async (isDone) => {
    while (!isDone()) await new Promise((resolve) => setTimeout(resolve, CHECK_PAUSE_MS));
  };

  window.waitForRequest = (requests, number) => waitUntil(() => requests.length >= number);

  window.waitForAnswer = (requests, number) =>
    waitUntil(() => requests[number - 1]?.endedAt !== undefined);
}

function findButton(label) {
  const button = visibleInMain('button').find((element) => shownText(element) === label);
  if (!button) throw new Error(`The page has no button "${label}"`);
  return button;
}

function visibleInMain(selector) {
  const main = document.querySelector('main');
  if (!main) throw new Error('The page has no main');
  return [...main.querySelectorAll(selector)].filter((element) =>
    element.checkVisibility({ visibilityProperty: true, opacityProperty: true }));
}

function boxOf(element) {
  const { x, y, width, height } = element.getBoundingClientRect();
  return { x, y, width, height };
}

// innerText puts line breaks between the items of a flex row
function shownText(element) {
  return element.innerText.trim().replace(/\s+/g, ' ');
}

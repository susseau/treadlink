// Proves the behavior of the tablet page in components/web_server/web/tablet in a headless Chrome
// with a substituted /api/status, and that a failing scenario reports its cause. The harness removes its
// temporary directory after each page.
// Run: node --test tools/tablet_page.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { pageSetup, withMobileTabletPage, withTabletPage } from './tablet_harness.mjs';

const CONNECTED = {
  wifi_state: 'connected',
  treadmill_connected: true,
  reconnecting: false,
  garmin_connected: true,
};
const WITHOUT_WATCH = { ...CONNECTED, garmin_connected: false };
const TREADMILL_CONNECTING = { ...CONNECTED, treadmill_connected: false, reconnecting: true };
const WITHOUT_TREADMILL = { ...CONNECTED, treadmill_connected: false };
const ALL_PROBLEMS = {
  wifi_state: 'ap_fallback',
  treadmill_connected: false,
  reconnecting: false,
  garmin_connected: false,
};

const ICON_ONLY = { hasIcon: true, text: '', crossedOut: false };
const ALL_ICONS_ONLY = [
  { name: 'Wi-Fi', ...ICON_ONLY },
  { name: 'Bieżnia', ...ICON_ONLY },
  { name: 'Zegarek', ...ICON_ONLY },
];
const WATCH_CROSSED_OUT = [
  { name: 'Wi-Fi', ...ICON_ONLY },
  { name: 'Bieżnia', ...ICON_ONLY },
  { name: 'Zegarek', hasIcon: true, text: 'Zegarek', crossedOut: true },
];
const WIFI_CROSSED_OUT = [
  { name: 'Wi-Fi', hasIcon: true, text: 'Wi-Fi', crossedOut: true },
  { name: 'Bieżnia', ...ICON_ONLY },
  { name: 'Zegarek', ...ICON_ONLY },
];

const LIGHT_BACKGROUND = 'rgb(241, 244, 244)';
const DARK_BACKGROUND = 'rgb(15, 21, 23)';

test('połączone urządzenia to same ikony', async () => {
  assert.deepEqual(await indicatorsFor(CONNECTED), ALL_ICONS_ONLY);
});

test('rozłączona bieżnia jest przekreślona i nazwana', async () => {
  const indicators = await indicatorsFor(WITHOUT_TREADMILL);
  assert.deepEqual(indicators, [
    { name: 'Wi-Fi', ...ICON_ONLY },
    { name: 'Bieżnia', hasIcon: true, text: 'Bieżnia', crossedOut: true },
    { name: 'Zegarek', ...ICON_ONLY },
  ]);
});

test('bieżnia w trakcie łączenia ma nazwę bez przekreślenia', async () => {
  const indicators = await indicatorsFor(TREADMILL_CONNECTING);
  assert.deepEqual(indicators, [
    { name: 'Wi-Fi', ...ICON_ONLY },
    { name: 'Bieżnia', hasIcon: true, text: 'Bieżnia', crossedOut: false },
    { name: 'Zegarek', ...ICON_ONLY },
  ]);
});

test('rozłączony zegarek jest przekreślony i nazwany', async () => {
  assert.deepEqual(await indicatorsFor(WITHOUT_WATCH), WATCH_CROSSED_OUT);
});

test('etykieta wskaźnika podaje nazwę i stan', async () => {
  const replies = [CONNECTED, TREADMILL_CONNECTING, WITHOUT_TREADMILL];
  const labels = await readAfterEach(replies, 'readLabels');
  assert.deepEqual(labels, [
    ['Wi-Fi: połączone', 'Bieżnia: połączone', 'Zegarek: połączone'],
    ['Wi-Fi: połączone', 'Bieżnia: łączenie', 'Zegarek: połączone'],
    ['Wi-Fi: połączone', 'Bieżnia: brak połączenia', 'Zegarek: połączone'],
  ]);
});

test('tylko wskaźnik problemu ma kolor ostrzeżenia', async () => {
  const replies = [CONNECTED, TREADMILL_CONNECTING, WITHOUT_TREADMILL];
  const colors = await readAfterEach(replies, 'readColors');
  const muted = 'rgb(83, 97, 102)';
  assert.deepEqual(colors, [
    [muted, muted, muted],
    [muted, muted, muted],
    [muted, 'rgb(143, 86, 0)', muted],
  ]);
});

test('Wi-Fi według stanu sieci', async () => {
  const cases = [
    { wifiState: 'connected', text: '', crossedOut: false },
    { wifiState: 'ap', text: '', crossedOut: false },
    { wifiState: 'connecting', text: 'Wi-Fi', crossedOut: false },
    { wifiState: 'ap_fallback', text: 'Wi-Fi', crossedOut: true },
  ];
  for (const { wifiState, text, crossedOut } of cases) {
    const indicators = await indicatorsFor({ ...CONNECTED, wifi_state: wifiState });
    assert.deepEqual(indicators, [
      { name: 'Wi-Fi', hasIcon: true, text, crossedOut },
      { name: 'Bieżnia', ...ICON_ONLY },
      { name: 'Zegarek', ...ICON_ONLY },
    ], wifiState);
  }
});

test('zmiana stanu widoczna bez odświeżania', async () => {
  const result = await openPage([CONNECTED, WITHOUT_WATCH], async (page) => {
    await page.reply(1);
    const before = page.window.readIndicators();
    page.window.loadedBeforeChange = true;
    await page.reply(2);
    return {
      before,
      after: page.window.readIndicators(),
      isSameLoad: page.window.loadedBeforeChange === true,
    };
  });
  assert.deepEqual(result, {
    before: ALL_ICONS_ONLY,
    after: WATCH_CROSSED_OUT,
    isSameLoad: true,
  });
});

test('tło i tytuł mają kolory motywu', async () => {
  const colors = await openPage([CONNECTED], async (page) => {
    await page.reply(1);
    const { document } = page.window;
    const title = [...document.querySelectorAll('body *')].find((element) =>
      element.children.length === 0 && element.textContent.trim() === 'Trening na dziś');
    if (!title) throw new Error('The page has no title "Trening na dziś"');
    return {
      background: page.window.getComputedStyle(document.body).backgroundColor,
      title: page.window.getComputedStyle(title).color,
    };
  });
  assert.deepEqual(colors, { background: LIGHT_BACKGROUND, title: 'rgb(20, 32, 34)' });
});

test('następne pytanie wychodzi sekundę po odpowiedzi', async () => {
  const requests = await openPage([CONNECTED], async (page) => {
    await page.reply(3);
    return page.requests.slice(0, 3);
  });
  assert.equal(requests.length, 3);
  assertGapsAtLeast(requests, 1000);
});

test('pytanie bez odpowiedzi jest przerwane po 3 s', async () => {
  const { firstRequest, indicators } = await openPage(['hang', CONNECTED], async (page) => {
    await page.reply(2);
    return { firstRequest: page.requests[0], indicators: page.window.readIndicators() };
  });
  const duration = firstRequest.endedAt - firstRequest.startedAt;
  assert.ok(Math.abs(duration - 3000) <= 100, `the first request took ${duration} ms`);
  assert.deepEqual(indicators, ALL_ICONS_ONLY);
});

test('do pierwszej odpowiedzi wskaźników nie ma', async () => {
  const result = await openPage(['hang', CONNECTED], async (page) => {
    await page.reply(1);
    const before = page.window.readIndicators();
    await page.reply(2);
    return { before, after: page.window.readIndicators() };
  });
  assert.deepEqual(result, { before: [], after: ALL_ICONS_ONLY });
});

test('ukryta karta przerywa pytanie i nie pyta', async () => {
  const result = await openPage(['hang'], async (page) => {
    await page.wait(500);
    const endedBeforeHiding = Number.isFinite(page.requests[0].endedAt);
    page.setHidden(true);
    await page.wait(0);
    const endedOnHiding = Number.isFinite(page.requests[0].endedAt);
    await page.wait(5000);
    return { endedBeforeHiding, endedOnHiding, requestCount: page.requests.length };
  });
  assert.deepEqual(result, { endedBeforeHiding: false, endedOnHiding: true, requestCount: 1 });
});

test('pokazana karta pyta od razu i tylko raz', async () => {
  const { soonAfterShowing, requests } = await openPage(['hang', 'hang'], async (page) => {
    await page.wait(500);
    page.setHidden(true);
    page.setHidden(false);
    await page.wait(100);
    const requestCount = page.requests.length;
    // Long enough for a request wrongly scheduled by the aborted one to overlap the second one
    await page.wait(5000);
    return { soonAfterShowing: requestCount, requests: page.requests };
  });
  assert.equal(soonAfterShowing, 2);
  // Hiding ends the first request at the moment of showing, so its end marks that moment
  const delay = requests[1].startedAt - requests[0].endedAt;
  assert.ok(delay <= 100, `the second request started ${delay} ms after showing`);
  assertGapsAtLeast(requests, 0);
});

test('nieudane pytanie zostawia ostatni stan', async () => {
  const failures = [
    'error',
    'offline',
    'not-json',
    {},
    { ...CONNECTED, treadmill_connected: 'true' },
    { ...CONNECTED, wifi_state: 'unknown' },
  ];
  for (const failure of failures) {
    const result = await openPage([WITHOUT_WATCH, failure], async (page) => {
      await page.reply(1);
      const before = page.window.readIndicators();
      await page.reply(2);
      return { before, after: page.window.readIndicators() };
    });
    assert.deepEqual(
      result,
      { before: WATCH_CROSSED_OUT, after: WATCH_CROSSED_OUT },
      JSON.stringify(failure),
    );
  }
});

test('błąd rysowania nie zatrzymuje odpytywania', async () => {
  const replies = [CONNECTED, CONNECTED, CONNECTED, WITHOUT_WATCH];
  const { errorCount, indicators } = await openPage(replies, async (page) => {
    // A stopped clock, already drawn by the second reply, cannot add its own drawing error
    page.setClock('18:42');
    await page.reply(2);
    const originalHeader = page.window.Header;
    page.window.Header = () => {
      throw new Error('drawing failed');
    };
    await page.reply(3);
    page.window.Header = originalHeader;
    await page.reply(4);
    return { errorCount: page.errors.length, indicators: page.window.readIndicators() };
  });
  assert.equal(errorCount, 1);
  assert.deepEqual(indicators, WATCH_CROSSED_OUT);
});

test('pierwsze wejście jest w jasnym motywie', async () => {
  for (const prefersDark of [false, true]) {
    const background = await openThemedPage({ prefersDark }, async (page) => {
      await page.reply(1);
      return page.window.readBackground();
    });
    assert.equal(background, LIGHT_BACKGROUND, `prefersDark: ${prefersDark}`);
  }
});

test('przełącznik zmienia motyw w obie strony', async () => {
  const backgrounds = await openThemedPage({}, async (page) => {
    await page.reply(1);
    page.window.clickThemeSwitch();
    const afterFirstClick = page.window.readBackground();
    page.window.clickThemeSwitch();
    return [afterFirstClick, page.window.readBackground()];
  });
  assert.deepEqual(backgrounds, [DARK_BACKGROUND, LIGHT_BACKGROUND]);
});

test('etykieta i ikona przełącznika zmieniają się od razu po kliknięciu', async () => {
  const switches = await openThemedPage({}, async (page) => {
    await page.reply(1);
    // No further reply is awaited, because the next status would redraw the switch by itself
    const atStart = page.window.readThemeSwitch();
    page.window.clickThemeSwitch();
    const afterFirstClick = page.window.readThemeSwitch();
    page.window.clickThemeSwitch();
    return [atStart, afterFirstClick, page.window.readThemeSwitch()];
  });
  assert.deepEqual(switches, [
    { label: 'Włącz ciemny motyw', icons: ['moon'] },
    { label: 'Włącz jasny motyw', icons: ['sun'] },
    { label: 'Włącz ciemny motyw', icons: ['moon'] },
  ]);
});

test('wybór zostaje po odświeżeniu', async () => {
  const background = await openThemedPage({}, async (page) => {
    await page.reply(1);
    page.window.clickThemeSwitch();
    await page.reload();
    await page.reply(1);
    return page.window.readBackground();
  });
  assert.equal(background, DARK_BACKGROUND);
});

test('motyw jest ustawiony przed skryptem strony', async () => {
  const saveDarkTheme = () => localStorage.setItem('treadlink-tablet-theme', 'dark');
  const options = { prepareStorage: saveDarkTheme, missingFiles: ['tablet.js'] };
  const background = await openThemedPage(options, (page) => page.window.readBackground());
  assert.equal(background, DARK_BACKGROUND);
});

test('zablokowany localStorage nie psuje przełącznika', async () => {
  const blockStorage = () => Object.defineProperty(window, 'localStorage', {
    get() {
      throw new DOMException('The test blocks localStorage', 'SecurityError');
    },
  });
  const backgrounds = await openThemedPage({ prepareStorage: blockStorage }, async (page) => {
    await page.reply(1);
    const atStart = page.window.readBackground();
    page.window.clickThemeSwitch();
    return [atStart, page.window.readBackground()];
  });
  assert.deepEqual(backgrounds, [LIGHT_BACKGROUND, DARK_BACKGROUND]);
});

test('pasek pokazuje godzinę', async () => {
  const clocks = await openPage([CONNECTED], async (page) => {
    page.setClock('07:05');
    await page.wait(1100);
    return page.window.readClocks();
  });
  assert.deepEqual(clocks, ['07:05']);
});

test('godzina zmienia się bez odpowiedzi urządzenia', async () => {
  const clocks = await openPage(['error'], async (page) => {
    // The second failure redraws the header, so the clock is read only after it
    await page.reply(2);
    page.setClock('18:42');
    await page.wait(1100);
    const before = page.window.readClocks();
    page.setClock('18:43');
    await page.wait(1100);
    return { before, after: page.window.readClocks() };
  });
  assert.deepEqual(clocks, { before: ['18:42'], after: ['18:43'] });
});

test('zegar rysuje pasek tylko po zmianie godziny', async () => {
  const drawCounts = await openPage(['error'], async (page) => {
    // Only the second failure in a row redraws the header, so later draws come from the clock
    await page.reply(2);
    page.setClock('18:42');
    await page.wait(1100);
    const originalHeader = page.window.Header;
    let drawCount = 0;
    page.window.Header = (props) => {
      drawCount += 1;
      return originalHeader(props);
    };
    await page.wait(2500);
    const inSameMinute = drawCount;
    page.setClock('18:43');
    await page.wait(1100);
    return { inSameMinute, afterMinuteChange: drawCount };
  });
  assert.deepEqual(drawCounts, { inSameMinute: 0, afterMinuteChange: 1 });
});

test('błąd rysowania nie zatrzymuje zegara', async () => {
  const result = await openPage(['error'], async (page) => {
    // Only the second failure in a row redraws the header, so later draws come from the clock
    await page.reply(2);
    page.setClock('18:42');
    await page.wait(1100);
    const originalHeader = page.window.Header;
    page.window.Header = () => {
      throw new Error('drawing failed');
    };
    page.setClock('18:43');
    await page.wait(1100);
    const errorCount = page.errors.length;
    page.window.Header = originalHeader;
    page.setClock('18:44');
    await page.wait(1100);
    return { errorCount, clocks: page.window.readClocks() };
  });
  assert.deepEqual(result, { errorCount: 1, clocks: ['18:44'] });
});

test('przekreślenie Wi-Fi dopiero po drugim nieudanym pytaniu', async () => {
  const indicators = await indicatorsAfterEach([WITHOUT_WATCH, 'error', 'error']);
  assert.deepEqual(indicators, [
    WATCH_CROSSED_OUT,
    WATCH_CROSSED_OUT,
    [
      { name: 'Wi-Fi', hasIcon: true, text: 'Wi-Fi', crossedOut: true },
      { name: 'Bieżnia', ...ICON_ONLY },
      { name: 'Zegarek', hasIcon: true, text: 'Zegarek', crossedOut: true },
    ],
  ]);
});

test('każdy rodzaj nieudanego pytania się liczy', async () => {
  for (const failure of ['offline', 'not-json', 'hang', {}]) {
    const indicators = await indicatorsAfterEach([CONNECTED, failure, failure]);
    assert.deepEqual(
      indicators,
      [ALL_ICONS_ONLY, ALL_ICONS_ONLY, WIFI_CROSSED_OUT],
      JSON.stringify(failure),
    );
  }
});

test('powrót danych przywraca wskaźnik i zeruje licznik', async () => {
  const replies = [CONNECTED, 'error', 'error', CONNECTED, 'error', CONNECTED];
  assert.deepEqual(await indicatorsAfterEach(replies), [
    ALL_ICONS_ONLY,
    ALL_ICONS_ONLY,
    WIFI_CROSSED_OUT,
    ALL_ICONS_ONLY,
    ALL_ICONS_ONLY,
    ALL_ICONS_ONLY,
  ]);
});

test('ukrycie karty nie liczy się jako nieudane pytanie', async () => {
  const result = await openPage([CONNECTED, 'error', 'hang'], async (page) => {
    await page.reply(2);
    await page.wait(1500);
    const countBeforeHiding = page.requests.length;
    const endedBeforeHiding = Number.isFinite(page.requests[2]?.endedAt);
    page.setHidden(true);
    page.setHidden(false);
    await page.wait(100);
    return { countBeforeHiding, endedBeforeHiding, indicators: page.window.readIndicators() };
  });
  assert.deepEqual(result, {
    countBeforeHiding: 3,
    endedBeforeHiding: false,
    indicators: ALL_ICONS_ONLY,
  });
});

test('brak danych od otwarcia strony', async () => {
  assert.deepEqual(await indicatorsAfterEach(['error', 'error']), [
    [],
    [{ name: 'Wi-Fi', hasIcon: true, text: 'Wi-Fi', crossedOut: true }],
  ]);
});

test('pełny pasek mieści się w oknie 1024 × 640', async () => {
  const { width, height, scrollWidth, parts } = await openPage([ALL_PROBLEMS], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    await page.wait(1100);
    return {
      width: page.window.innerWidth,
      height: page.window.innerHeight,
      scrollWidth: page.window.document.documentElement.scrollWidth,
      parts: page.window.readHeaderParts(),
    };
  });
  assert.deepEqual({ width, height }, { width: 1024, height: 640 });
  assert.deepEqual(
    parts.map(({ text }) => text),
    ['Trening na dziś', 'Wi-Fi', 'Bieżnia', 'Zegarek', 'Włącz pełny ekran', 'Włącz ciemny motyw', '18:42'],
  );
  assert.ok(scrollWidth <= 1024, `document is ${scrollWidth} px wide`);
  assertNoOverlap(parts);
});

test('strona ma skalę okna już przy pierwszym rysowaniu', async () => {
  const recordFirstDrawing = () => {
    new MutationObserver((changes, observer) => {
      const header = document.querySelector('header');
      if (!header) return;
      observer.disconnect();
      // Runs right after the script that drew the header, so before the browser shows it
      const { left, right } = header.getBoundingClientRect();
      window.firstDrawing = { left, right };
    }).observe(document, { childList: true, subtree: true });
  };
  const options = {
    replies: [CONNECTED],
    beforeLoad: recordFirstDrawing,
    windowSize: { width: 1024, height: 320 },
  };
  const firstDrawing = await withTabletPage(options, (page) => page.window.firstDrawing);
  assert.deepEqual(firstDrawing, { left: 256, right: 768 });
});

test('przycisk włącza i wyłącza pełny ekran całej strony', async () => {
  const states = await openThemedPage({}, async (page) => {
    await page.reply(1);
    const atStart = page.window.readFullScreen();
    page.window.clickFullScreenSwitch();
    await page.wait(100);
    const afterFirstClick = page.window.readFullScreen();
    page.window.clickFullScreenSwitch();
    await page.wait(100);
    return [atStart, afterFirstClick, page.window.readFullScreen()];
  });
  assert.deepEqual(states, [
    { element: 'none', label: 'Włącz pełny ekran', icons: ['maximize'] },
    { element: 'HTML', label: 'Wyłącz pełny ekran', icons: ['minimize'] },
    { element: 'none', label: 'Włącz pełny ekran', icons: ['maximize'] },
  ]);
});

test('wyjście z pełnego ekranu gestem zmienia przycisk', async () => {
  const state = await openThemedPage({}, async (page) => {
    await page.reply(1);
    page.window.clickFullScreenSwitch();
    await page.wait(100);
    page.leaveFullScreen();
    // Shorter than the pause before the next status, which would redraw the button by itself
    await page.wait(100);
    return page.window.readFullScreen();
  });
  assert.deepEqual(state, { element: 'none', label: 'Włącz pełny ekran', icons: ['maximize'] });
});

test('przycisk pełnego ekranu jest tylko tam, gdzie przeglądarka go pozwala', async () => {
  const counts = [];
  for (const fullScreen of ['allowed', 'unavailable']) {
    counts.push(await openThemedPage({ fullScreen }, async (page) => {
      await page.reply(1);
      return page.window.countFullScreenSwitches();
    }));
  }
  assert.deepEqual(counts, [1, 0]);
});

test('odrzucony pełny ekran nie psuje strony', async () => {
  const result = await openThemedPage({ fullScreen: 'rejected' }, async (page) => {
    await page.reply(1);
    page.window.clickFullScreenSwitch();
    await page.wait(100);
    const { label } = page.window.readFullScreen();
    page.window.clickThemeSwitch();
    return { label, errors: page.errors, background: page.window.readBackground() };
  });
  assert.equal(result.label, 'Włącz pełny ekran');
  assert.equal(result.errors.length, 1);
  assert.match(result.errors[0], /The test rejects the full screen/);
  assert.equal(result.background, DARK_BACKGROUND);
});

test('przycisk pełnego ekranu stoi przed przełącznikiem motywu i wygląda jak on', async () => {
  const { light, dark } = await openThemedPage({}, async (page) => {
    await page.reply(1);
    const inLightTheme = page.window.readFullScreenSwitchLook();
    page.window.clickThemeSwitch();
    return { light: inLightTheme, dark: page.window.readFullScreenSwitchLook() };
  });
  // The theme switch starts at x 852, after a gap of 12 px
  assert.deepEqual(light, {
    box: { x: 792, y: 8, width: 48, height: 48 },
    colors: ['rgb(20, 32, 34)', 'rgb(251, 252, 252)', 'rgb(207, 216, 218)'],
  });
  assert.deepEqual(dark.colors, ['rgb(238, 243, 243)', 'rgb(26, 36, 39)', 'rgb(47, 61, 65)']);
});

test('wejście w pełny ekran i wyjście z niego przelicza skalę', async () => {
  const options = {
    status: CONNECTED,
    windowSize: { width: 1024, height: 320 },
    beforeLoad: pageSetup([fullScreenSwitches], [installFullScreenControls]),
  };
  const widths = await withMobileTabletPage(options, async (page) => {
    const switchWidth = () => page.read(() => window.readFullScreenSwitchLook().box.width);
    await page.waitUntil(() => window.countFullScreenSwitches() === 1);
    const withBars = await switchWidth();
    await page.read(() => window.clickFullScreenSwitch());
    await page.resize({ width: 1024, height: 640 });
    await page.waitUntil(() => document.getElementById('app').style.transform === 'scale(1)');
    const inFullScreen = await switchWidth();
    await page.read(() => window.harness.leaveFullScreen());
    await page.resize({ width: 1024, height: 320 });
    await page.waitUntil(() => document.getElementById('app').style.transform !== 'scale(1)');
    return [withBars, inFullScreen, await switchWidth()];
  });
  assert.deepEqual(widths, [24, 48, 24]);
});

test('usługą treningów w teście jest tylko adres z ustawień', async () => {
  const answers = await withTabletPage({ replies: [CONNECTED] }, async (page) => {
    const urls = [
      'http://garmin.test/api/workout/today',
      'http://other.test/api/workout/today',
      'http://garmin.test/other/api/workout/today',
    ];
    const isAnswered = (url) => {
      try {
        page.window.fetch(url);
        return true;
      } catch {
        return false;
      }
    };
    return urls.map(isAnswered);
  });
  assert.deepEqual(answers, [true, false, false]);
});

test('błąd scenariusza dociera do testu z przyczyną', async () => {
  const throwAtOnce = () => {
    throw new Error('thrown at once');
  };
  const rejectWithText = () => Promise.reject('rejected without an Error');
  await assert.rejects(openPage([CONNECTED], throwAtOnce), /thrown at once/);
  await assert.rejects(openPage([CONNECTED], rejectWithText), /rejected without an Error/);
  await assert.rejects(openPage([CONNECTED], (page) => ({ window: page.window })), /The scenario failed/);
  await assert.rejects(openPage([CONNECTED], () => undefined), /returned no value/);
  await assert.rejects(openPage([CONNECTED], () => () => {}), /returned no value/);
});

function indicatorsFor(status) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readIndicators();
  });
}

function indicatorsAfterEach(replies) {
  return readAfterEach(replies, 'readIndicators');
}

// Returns a list with the results of the named window reader after each of the replies
function readAfterEach(replies, readerName) {
  const readReplies = async (page, replyCount, reader) => {
    const results = [];
    for (let number = 1; number <= replyCount; number += 1) {
      await page.reply(number);
      results.push(page.window[reader]());
    }
    return results;
  };
  // The harness puts the scenario into the page as source code, so its arguments are joined as text
  return openPage(replies, `(page) => (${readReplies})(page, ${replies.length}, '${readerName}')`);
}

function openPage(replies, runScenario) {
  const beforeLoad = pageSetup(
    [visibleIndicators, isVisible, themeSwitches, fullScreenSwitches],
    [installIndicatorReader, installHeaderPartsReader],
  );
  return withTabletPage({ replies, beforeLoad }, runScenario);
}

function openThemedPage({ prepareStorage = () => {}, ...options }, runScenario) {
  const beforeLoad = pageSetup(
    [themeSwitches, fullScreenSwitches],
    [prepareStorage, installThemeControls, installFullScreenControls],
  );
  return withTabletPage({ replies: [CONNECTED], beforeLoad, ...options }, runScenario);
}

function assertGapsAtLeast(requests, minimumMs) {
  requests.slice(1).forEach((request, index) => {
    const previous = requests[index];
    assert.ok(Number.isFinite(previous.endedAt), `request ${index + 1} has not ended`);
    const gap = request.startedAt - previous.endedAt;
    assert.ok(gap >= minimumMs, `request ${index + 2} started ${gap} ms after the previous one ended`);
  });
}

function assertNoOverlap(parts) {
  parts.forEach((part, index) => {
    parts.slice(index + 1).forEach((other) => {
      const isApart = part.right <= other.left || other.right <= part.left
        || part.bottom <= other.top || other.bottom <= part.top;
      assert.ok(isApart, `"${part.text}" overlaps "${other.text}"`);
    });
  });
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// the helpers given to pageSetup. Scenarios run in the browser too and cannot reach the functions of
// this file, so the installers put the readers and controls on the window.

function installThemeControls() {
  // Each selector matches a shape that only this icon has
  const ICON_SHAPES = { moon: 'svg path[d^="M20.985 12.486"]', sun: 'svg circle[r="4"]' };

  window.readBackground = () => getComputedStyle(document.body).backgroundColor;
  window.clickThemeSwitch = () => findThemeSwitch().click();
  window.readThemeSwitch = () => {
    const themeSwitch = findThemeSwitch();
    return {
      label: themeSwitch.getAttribute('aria-label'),
      icons: Object.keys(ICON_SHAPES).filter((icon) => themeSwitch.querySelector(ICON_SHAPES[icon])),
    };
  };

  function findThemeSwitch() {
    const [themeSwitch] = themeSwitches();
    if (!themeSwitch) throw new Error('The page has no theme switch');
    return themeSwitch;
  }
}

function installFullScreenControls() {
  // Each selector matches a shape that only this icon has
  const ICON_SHAPES = { maximize: 'svg path[d^="M8 3H5"]', minimize: 'svg path[d^="M8 3v3"]' };

  window.countFullScreenSwitches = () => fullScreenSwitches().length;
  window.clickFullScreenSwitch = () => findFullScreenSwitch().click();
  window.readFullScreen = () => {
    const fullScreenSwitch = findFullScreenSwitch();
    return {
      element: document.fullscreenElement?.tagName ?? 'none',
      label: fullScreenSwitch.getAttribute('aria-label'),
      icons: Object.keys(ICON_SHAPES).filter((icon) => fullScreenSwitch.querySelector(ICON_SHAPES[icon])),
    };
  };
  window.readFullScreenSwitchLook = () => {
    const { x, y, width, height } = findFullScreenSwitch().getBoundingClientRect();
    const { color, backgroundColor, borderTopColor } = getComputedStyle(findFullScreenSwitch());
    return { box: { x, y, width, height }, colors: [color, backgroundColor, borderTopColor] };
  };

  function findFullScreenSwitch() {
    const [fullScreenSwitch] = fullScreenSwitches();
    if (!fullScreenSwitch) throw new Error('The page has no full screen switch');
    return fullScreenSwitch;
  }
}

function installIndicatorReader() {
  const CROSS_OUT_PATH = 'M3 3l22 22';

  window.readIndicators = () => visibleIndicators()
    .map(({ name, element }) => describeIndicator(name, element));
  window.readLabels = () => visibleIndicators()
    .map(({ element }) => element.getAttribute('aria-label'));
  window.readColors = () => visibleIndicators()
    .map(({ element }) => getComputedStyle(element).color);

  function describeIndicator(name, element) {
    const shapes = [...element.querySelectorAll('svg *')].filter(isVisible);
    const crossOuts = shapes.filter((shape) => shape.getAttribute('d') === CROSS_OUT_PATH);
    return {
      name,
      hasIcon: shapes.length > crossOuts.length,
      text: element.innerText.trim(),
      crossedOut: crossOuts.length > 0,
    };
  }
}

function installHeaderPartsReader() {
  // Accepts an hour without the leading zero, so that a test shows the wrong text
  const CLOCK_TEXT = /^\d{1,2}:\d{2}$/;

  window.readClocks = () => visibleTexts(CLOCK_TEXT).map((element) => element.textContent.trim());
  window.readHeaderParts = () => [
    ...visibleTexts(/^Trening na dziś$/),
    ...visibleIndicators().map(({ element }) => element),
    ...fullScreenSwitches().filter(isVisible),
    ...themeSwitches().filter(isVisible),
    ...visibleTexts(CLOCK_TEXT),
  ].map(describePart);

  function visibleTexts(pattern) {
    return [...document.querySelectorAll('body *')].filter((element) =>
      element.children.length === 0 && pattern.test(element.textContent.trim()) && isVisible(element));
  }

  function describePart(element) {
    const { left, right, top, bottom } = element.getBoundingClientRect();
    const text = element.innerText.trim() || element.getAttribute('aria-label');
    return { text, left, right, top, bottom };
  }
}

function visibleIndicators() {
  return ['Wi-Fi', 'Bieżnia', 'Zegarek'].flatMap((name) =>
    [...document.querySelectorAll(`[aria-label^="${name}"]`)]
      .filter(isVisible)
      .map((element) => ({ name, element })));
}

function isVisible(element) {
  const { width, height } = element.getBoundingClientRect();
  return width > 0 && height > 0
    && element.checkVisibility({ visibilityProperty: true, opacityProperty: true });
}

function themeSwitches() {
  return [...document.querySelectorAll('button[aria-label$=" motyw"]')];
}

function fullScreenSwitches() {
  return [...document.querySelectorAll('button[aria-label$=" pełny ekran"]')];
}

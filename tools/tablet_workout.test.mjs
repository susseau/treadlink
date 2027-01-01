// Proves the workout screen of the tablet page in components/web_server/web/tablet: its title, its
// numbers, their colors and places, its end button, and its fit in windows of other sizes, in a headless
// Chrome with a substituted /api/status and /api/workout/stop. The harness removes its temporary
// directory after each page.
// Run: node --test tools/tablet_workout.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  assertBox,
  boxOf,
  isVisible,
  pageSetup,
  shownText,
  withMobileTabletPage,
  withTabletPage,
} from './tablet_harness.mjs';

const RUNNING = {
  wifi_state: 'connected',
  treadmill_connected: true,
  reconnecting: false,
  garmin_connected: true,
  hr_bpm: 142,
  speed_kmh: 9.4,
  incline_pct: 1,
  belt_stopped: false,
  workout: {
    state: 'running',
    remaining_s: 1722,
    duration_s: 3000,
    distance_m: 2950,
    step_remaining_s: 45,
  },
};
const IDLE = withWorkout({
  state: 'idle',
  remaining_s: null,
  duration_s: null,
  distance_m: null,
  step_remaining_s: null,
});
const RUNNING_NUMBERS = {
  'Tętno': '142',
  'Do końca fazy': '0:45',
  'Od startu': '21:18 / 50:00',
  'Do końca treningu': '28:42',
};
// U+2212, which looks almost the same as a hyphen
const MINUS_SIGN = '\u2212';

test('trwający trening pokazuje tętno i czasy', async () => {
  assertNumbers(await numbersFor(RUNNING), RUNNING_NUMBERS);
});

test('wartości zmieniają się bez odświeżania', async () => {
  const changed = { ...withWorkout({ step_remaining_s: 44 }), hr_bpm: 143 };
  const { before, after, isSameLoad } = await openPage([RUNNING, changed], async (page) => {
    await page.reply(1);
    const numbers = page.window.readNumbers();
    page.window.loadedBeforeChange = true;
    await page.reply(2);
    return {
      before: numbers,
      after: page.window.readNumbers(),
      isSameLoad: page.window.loadedBeforeChange === true,
    };
  });
  assertNumbers(before, { 'Tętno': '142', 'Do końca fazy': '0:45' });
  assertNumbers(after, { 'Tętno': '143', 'Do końca fazy': '0:44' });
  assert.equal(isSameLoad, true);
});

test('minuty nie przechodzą w godziny', async () => {
  const numbers = await numbersFor(withWorkout({ remaining_s: 3900, duration_s: 7200 }));
  assertNumbers(numbers, { 'Do końca treningu': '65:00', 'Od startu': '55:00 / 120:00' });
});

test('brak tętna to kreska', async () => {
  const { numbers, color } = await openPage([{ ...RUNNING, hr_bpm: 0 }], async (page) => {
    await page.reply(1);
    return { numbers: page.window.readNumbers(), color: page.window.readNumberColor('Tętno') };
  });
  assertNumbers(numbers, { 'Tętno': '–' });
  assert.equal(color, 'rgb(83, 97, 102)');
});

test('liczby widać w stanach treningu', async () => {
  for (const state of ['running', 'hr_lost', 'hr_high', 'finished', 'stopped']) {
    assertNumbers(await numbersFor(withWorkout({ state })), RUNNING_NUMBERS, state);
  }

  const { workout, ...withoutWorkout } = RUNNING;
  const statusesWithoutNumbers = { idle: IDLE, 'no workout field': withoutWorkout };
  for (const [name, status] of Object.entries(statusesWithoutNumbers)) {
    const shown = await numbersAndWifiLabelFor(status);
    assert.deepEqual(shown, { numbers: {}, wifiLabel: 'Wi-Fi: połączone' }, name);
  }

  // The screen of an armed workout has a number of its own, the duration of the plan
  const armedStatus = withWorkout({ state: 'armed', remaining_s: 3000, distance_m: 0 });
  const armed = await numbersAndWifiLabelFor(armedStatus);
  assert.equal(armed.wifiLabel, 'Wi-Fi: połączone', 'armed');
  for (const label of Object.keys(RUNNING_NUMBERS)) {
    assert.equal(armed.numbers[label], undefined, `armed: ${label}`);
  }
});

test('utrata połączenia zostawia ostatnie liczby', async () => {
  const replies = [RUNNING, 'offline', 'offline'];
  const { numbers, wifiLabel } = await openPage(replies, async (page) => {
    await page.reply(3);
    return { numbers: page.window.readNumbers(), wifiLabel: page.window.readWifiLabel() };
  });
  assertNumbers(numbers, { 'Tętno': '142' });
  assert.equal(wifiLabel, 'Wi-Fi: brak połączenia');
});

test('liczby stoją tak jak w projekcie', async () => {
  const { heartRate, stepRemaining } = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    return {
      heartRate: page.window.readNumberBox('Tętno'),
      stepRemaining: page.window.readNumberBox('Do końca fazy'),
    };
  });
  assertBox(heartRate, { x: 100, y: 384, width: 392, height: 128 }, 'Tętno');
  assertBox(stepRemaining, { x: 532, y: 384, width: 392, height: 128 }, 'Do końca fazy');
});

test('kolory liczb idą za motywem', async () => {
  const colors = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    const light = page.window.readNumberColor('Tętno');
    page.window.document.querySelector('button[aria-label="Włącz ciemny motyw"]').click();
    return { light, dark: page.window.readNumberColor('Tętno') };
  });
  assert.deepEqual(colors, { light: 'rgb(207, 63, 27)', dark: 'rgb(255, 127, 85)' });
});

test('dystans, tempo, nachylenie i prędkość', async () => {
  assertNumbers(await numbersFor(RUNNING), {
    'Dystans': '2,95 km',
    'Tempo': '6:23 min/km',
    'Nachylenie': '1,0 %',
    'Prędkość': '9,4 km/h',
  });
});

test('znacznik kilometrów pokazuje pełne i bieżący', async () => {
  const expectedMarkers = [
    { distance_m: 2950, squares: 2, progressPercent: 95 },
    { distance_m: 0, squares: 0, progressPercent: 0 },
    { distance_m: 12300, squares: 2, progressPercent: 30 },
  ];
  for (const { distance_m, squares, progressPercent } of expectedMarkers) {
    const marker = await kilometerMarkerFor(distance_m);
    assert.equal(marker.squareWidths.length, squares, `squares at ${distance_m} m`);
    assert.equal(marker.progressPercent, progressPercent, `progress at ${distance_m} m`);
  }
});

test('dystans nie wyprzedza pełnego kilometra', async () => {
  const { numbers, marker } = await openPage([withWorkout({ distance_m: 2999 })], async (page) => {
    await page.reply(1);
    return { numbers: page.window.readNumbers(), marker: page.window.readKilometerMarker() };
  });
  assertNumbers(numbers, { 'Dystans': '2,99 km' });
  assert.equal(marker.squareWidths.length, 2);
});

test('stojący pas nie ma tempa ani prędkości', async () => {
  const numbers = await numbersFor({ ...RUNNING, belt_stopped: true, speed_kmh: 9.4 });
  assertNumbers(numbers, { 'Tempo': '–', 'Prędkość': '0,0 km/h' });
});

test('bardzo wolny pas nie ma tempa', async () => {
  const numbers = await numbersFor({ ...RUNNING, speed_kmh: 0.9 });
  assertNumbers(numbers, { 'Tempo': '–', 'Prędkość': '0,9 km/h' });
});

test('ujemne nachylenie ma minus', async () => {
  const numbers = await numbersFor({ ...RUNNING, incline_pct: -2 });
  assertNumbers(numbers, { 'Nachylenie': `${MINUS_SIGN}2,0 %` });
});

test('nachylenie i prędkość stoją tak jak w projekcie', async () => {
  const { incline, speed } = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    return {
      incline: page.window.readNumberBox('Nachylenie'),
      speed: page.window.readNumberBox('Prędkość'),
    };
  });
  assertBox(incline, { x: 0, y: 428, width: 212, height: 212 }, 'Nachylenie');
  assertBox(speed, { x: 812, y: 428, width: 212, height: 212 }, 'Prędkość');
});

test('części pasa liczb nie nachodzą na siebie', async () => {
  const boxes = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    return ['Od startu', 'Do końca treningu', 'Dystans', 'Tempo']
      .map((label) => ({ label, ...page.window.readNumberBox(label) }));
  });
  const fromLeft = boxes.toSorted((one, other) => one.x - other.x);
  let freeFrom = 32;
  for (const { label, x, width } of fromLeft) {
    assert.ok(x >= freeFrom, `${label} starts at ${x} px, before ${freeFrom} px`);
    freeFrom = x + width;
  }
  assert.ok(freeFrom <= 992, `the last part ends at ${freeFrom} px, after 992 px`);
});

test('od pięciu pełnych kilometrów znacznik jest węższy', async () => {
  assert.deepEqual((await kilometerMarkerFor(4999)).squareWidths, [14, 14, 14, 14]);
  assert.deepEqual((await kilometerMarkerFor(5000)).squareWidths, [6, 6, 6, 6, 6]);
});

test('pasek pokazuje nazwę treningu', async () => {
  assert.equal(await titleFor(withWorkout({ name: 'Próg 3×8' })), 'Próg 3×8');
});

test('trening bez nazwy to Trening', async () => {
  for (const name of [null, '  ']) {
    assert.equal(await titleFor(withWorkout({ name })), 'Trening', `name: ${JSON.stringify(name)}`);
  }
});

test('poza treningiem tytuł to Trening na dziś', async () => {
  for (const workout of [{ state: 'idle', name: null }, { state: 'armed', name: 'Próg 3×8' }]) {
    assert.equal(await titleFor(withWorkout(workout)), 'Trening na dziś', workout.state);
  }
});

test('długa nazwa nie nachodzi na wskaźniki', async () => {
  const name = 'W'.repeat(60);
  // Disconnected devices show their names too, so the indicators take the most space
  const status = { ...withWorkout({ name }), treadmill_connected: false, garmin_connected: false };
  const { title, layout } = await openPage([status], async (page) => {
    await page.reply(1);
    return { title: page.window.readTitle(), layout: page.window.readTitleLayout() };
  });
  assert.equal(title, name);
  const { end, indicatorsStart, height, fontSize } = layout;
  assert.ok(end <= indicatorsStart, `the title ends at ${end} px, after ${indicatorsStart} px`);
  assert.ok(height < 2 * fontSize, `the title is ${height} px high, more than one line of ${fontSize} px`);
});

test('pierwsze dotknięcie pyta', async () => {
  const shown = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.wait(100);
    return {
      label: page.window.readEndButtonLabel(),
      background: page.window.readEndButtonBackground(),
      stops: page.stopRequests.length,
    };
  });
  assert.deepEqual(shown, { label: 'Na pewno?', background: 'rgb(207, 63, 27)', stops: 0 });
});

test('drugie dotknięcie kończy trening', async () => {
  // The fifth request starts about 4 s after the first one, so after the second tap
  const replies = [RUNNING, RUNNING, RUNNING, RUNNING, IDLE];
  const shown = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.wait(2900);
    page.window.tapEndButton();
    await page.reply(5);
    return { stops: page.stopRequests.length, numbers: page.window.readNumbers() };
  });
  assert.deepEqual(shown, { stops: 1, numbers: {} });
});

test('po 3 s przycisk wraca', async () => {
  const shown = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.wait(3100);
    const labelAfterPause = page.window.readEndButtonLabel();
    page.window.tapEndButton();
    await page.wait(100);
    return {
      labelAfterPause,
      labelAfterNextTap: page.window.readEndButtonLabel(),
      stops: page.stopRequests.length,
    };
  });
  assert.deepEqual(shown, { labelAfterPause: 'Zakończ', labelAfterNextTap: 'Na pewno?', stops: 0 });
});

test('trzecie dotknięcie nie wysyła drugiego stopu', async () => {
  const stops = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.wait(10);
    page.window.tapEndButton();
    // Shorter than the answer to the stop takes
    await page.wait(10);
    page.window.tapEndButton();
    await page.wait(100);
    return page.stopRequests.length;
  });
  assert.equal(stops, 1);
});

test('nieudane Zakończ mówi o tym', async () => {
  const expectedFailures = [
    { stopReply: 'error', failsAfterMs: 20 },
    { stopReply: 'offline', failsAfterMs: 20 },
    { stopReply: 'hang', failsAfterMs: 3000 },
  ];
  for (const { stopReply, failsAfterMs } of expectedFailures) {
    const { waitedMs, ...labels } = await openPage([RUNNING], async (page) => {
      await page.reply(1);
      page.window.tapEndButton();
      await page.wait(100);
      page.window.tapEndButton();
      while (page.stopRequests[0]?.endedAt === undefined) await page.wait(10);
      await page.wait(100);
      const labelAfterFailure = page.window.readEndButtonLabel();
      await page.wait(3100);
      const [{ startedAt, endedAt }] = page.stopRequests;
      return {
        waitedMs: endedAt - startedAt,
        labelAfterFailure,
        labelAfterPause: page.window.readEndButtonLabel(),
      };
    }, { stopReplies: [stopReply] });
    assert.deepEqual(labels, { labelAfterFailure: 'Nie udało się', labelAfterPause: 'Zakończ' }, stopReply);
    assert.ok(Math.abs(waitedMs - failsAfterMs) <= 50, `${stopReply}: failed after ${waitedMs} ms`);
  }
});

test('przycisk wraca, gdy ekran zostaje po udanym stopie', async () => {
  const shown = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.wait(100);
    page.window.tapEndButton();
    while (page.stopRequests[0]?.endedAt === undefined) await page.wait(10);
    const labelAfterStop = page.window.readEndButtonLabel();
    await page.wait(3100);
    return {
      labelAfterStop,
      labelAfterPause: page.window.readEndButtonLabel(),
      stops: page.stopRequests.length,
    };
  }, { stopReplies: [{}] });
  assert.deepEqual(shown, { labelAfterStop: 'Na pewno?', labelAfterPause: 'Zakończ', stops: 1 });
});

test('dotknięcie po błędzie znowu pyta', async () => {
  const shown = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.wait(100);
    page.window.tapEndButton();
    await page.wait(100);
    const labelAfterFailure = page.window.readEndButtonLabel();
    page.window.tapEndButton();
    await page.wait(10);
    const labelAfterNextTap = page.window.readEndButtonLabel();
    const stopsBeforeConfirming = page.stopRequests.length;
    page.window.tapEndButton();
    await page.wait(100);
    return {
      labelAfterFailure,
      labelAfterNextTap,
      stopsBeforeConfirming,
      stopsAfterConfirming: page.stopRequests.length,
    };
  }, { stopReplies: ['error', {}] });
  assert.deepEqual(shown, {
    labelAfterFailure: 'Nie udało się',
    labelAfterNextTap: 'Na pewno?',
    stopsBeforeConfirming: 1,
    stopsAfterConfirming: 2,
  });
});

test('nowy status nie kasuje pytania', async () => {
  const replies = [45, 44, 43].map((step_remaining_s) => withWorkout({ step_remaining_s }));
  const { label, numbers } = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapEndButton();
    await page.reply(3);
    return { label: page.window.readEndButtonLabel(), numbers: page.window.readNumbers() };
  });
  assertNumbers(numbers, { 'Do końca fazy': '0:43' });
  assert.equal(label, 'Na pewno?');
});

test('Zakończ widać tylko w trwającym treningu', async () => {
  const expectedLabels = {
    running: 'Zakończ',
    hr_lost: 'Zakończ',
    hr_high: 'Zakończ',
    finished: null,
    stopped: null,
  };
  for (const [state, expectedLabel] of Object.entries(expectedLabels)) {
    const label = await openPage([withWorkout({ state })], async (page) => {
      await page.reply(1);
      return page.window.readEndButtonLabel();
    });
    assert.equal(label, expectedLabel, state);
  }
});

test('Zakończ stoi tak jak w projekcie', async () => {
  const box = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    return page.window.readEndButtonBox();
  });
  assertBox(box, { x: 518, y: 528, width: 294, height: 96 }, 'Zakończ');
});

test('w oknie 1024 × 550 ekran mieści się bez przewijania', async () => {
  const layout = await layoutIn({ width: 1024, height: 550 });
  // The scale is 550 / 640 = 0.859375, which leaves 72 px on each side
  assertBox(layout.endButton, { x: 517.2, y: 453.8, width: 252.7, height: 82.5 }, 'Zakończ');
  assertBox(layout.incline, { x: 72, y: 367.8, width: 182.2, height: 182.2 }, 'Nachylenie');
  assertBox(layout.speed, { x: 769.8, y: 367.8, width: 182.2, height: 182.2 }, 'Prędkość');
  assert.deepEqual(layout.scrolling, { horizontal: false, vertical: false });
});

test('w oknie węższym niż 1024 ekran mieści się bez przewijania', async () => {
  const layout = await layoutIn({ width: 768, height: 640 });
  // The scale is 768 / 1024 = 0.75
  assertBox(layout.endButton, { x: 388.5, y: 396, width: 220.5, height: 72 }, 'Zakończ');
  assertBox(layout.incline, { x: 0, y: 321, width: 159, height: 159 }, 'Nachylenie');
  assertBox(layout.speed, { x: 609, y: 321, width: 159, height: 159 }, 'Prędkość');
  assert.deepEqual(layout.scrolling, { horizontal: false, vertical: false });
});

test('w większym oknie ekran ma rozmiar z projektu i stoi na środku szerokości', async () => {
  const layout = await layoutIn({ width: 1280, height: 800 });
  assertBox(layout.endButton, { x: 646, y: 528, width: 294, height: 96 }, 'Zakończ');
  assertBox(layout.incline, { x: 128, y: 428, width: 212, height: 212 }, 'Nachylenie');
  assertBox(layout.speed, { x: 940, y: 428, width: 212, height: 212 }, 'Prędkość');
});

test('okno 1024 × 640 ma układ z projektu', async () => {
  const layout = await layoutIn({ width: 1024, height: 640 });
  assertBox(layout.endButton, { x: 518, y: 528, width: 294, height: 96 }, 'Zakończ');
  assertBox(layout.incline, { x: 0, y: 428, width: 212, height: 212 }, 'Nachylenie');
  assertBox(layout.speed, { x: 812, y: 428, width: 212, height: 212 }, 'Prędkość');
  assertBox(layout.themeSwitch, { x: 852, y: 8, width: 48, height: 48 }, 'przełącznik motywu');
  assert.deepEqual(layout.scrolling, { horizontal: false, vertical: false });
});

test('zmiana rozmiaru okna przelicza skalę bez odświeżania', async () => {
  const options = { windowSize: { width: 1024, height: 640 }, beforeLoad: endButtonSetup() };
  const { fullScreen, withBars, fullScreenAgain, isSameLoad } = await openMobilePage(options, async (page) => {
    await page.read(() => { window.loadedBeforeChange = true; });
    const atStart = await page.read(() => window.readEndButtonBox());
    await page.resize({ width: 1024, height: 550 });
    await page.waitUntil(() => document.getElementById('app').style.transform !== 'scale(1)');
    const inLowerWindow = await page.read(() => window.readEndButtonBox());
    await page.resize({ width: 1024, height: 640 });
    await page.waitUntil(() => document.getElementById('app').style.transform === 'scale(1)');
    return {
      fullScreen: atStart,
      withBars: inLowerWindow,
      fullScreenAgain: await page.read(() => window.readEndButtonBox()),
      isSameLoad: await page.read(() => window.loadedBeforeChange === true),
    };
  });
  const designed = { x: 518, y: 528, width: 294, height: 96 };
  assertBox(fullScreen, designed, 'Zakończ at the start');
  assertBox(withBars, { x: 517.2, y: 453.8, width: 252.7, height: 82.5 }, 'Zakończ in the lower window');
  assertBox(fullScreenAgain, designed, 'Zakończ after the return');
  assert.equal(isSameLoad, true);
});

// After a switch to the full screen a tablet kept the scale of the lower window with the browser's bars
test('ekran wypełnia powiększone okno także bez zdarzenia resize', async () => {
  const options = {
    windowSize: { width: 1024, height: 541 },
    beforeLoad: endButtonSetup([blockResizeEvents]),
  };
  const endButton = await openMobilePage(options, async (page) => {
    await page.resize({ width: 1024, height: 640 });
    await page.waitUntil(() => document.getElementById('app').style.transform === 'scale(1)');
    return page.read(() => window.readEndButtonBox());
  });
  assertBox(endButton, { x: 518, y: 528, width: 294, height: 96 }, 'Zakończ');
});

test('dotknięcie trafia w przeskalowany Zakończ', async () => {
  const label = await openPage([RUNNING], async (page) => {
    await page.reply(1);
    // The middle of the button at the scale of this window
    page.window.document.elementFromPoint(643, 495)?.click();
    await page.wait(100);
    return page.window.readEndButtonLabel();
  }, { windowSize: { width: 1024, height: 550 } });
  assert.equal(label, 'Na pewno?');
});

// Chrome on a tablet zooms out by itself when the window gets narrower, unless the page forbids it
test('na tablecie zwężone okno zmniejsza ekran raz, a Zakończ dalej działa', async () => {
  const options = { windowSize: { width: 1024, height: 640 } };
  const { view, label } = await openMobilePage(options, async (page) => {
    await page.resize({ width: 800, height: 640 });
    await page.waitUntil(() => document.getElementById('app').style.transform !== 'scale(1)');
    const viewAfterResize = await page.read(() => {
      const { scrollWidth, clientWidth, scrollHeight, clientHeight } = document.documentElement;
      return {
        windowWidth: window.innerWidth,
        zoom: window.visualViewport.scale,
        pageWidth: document.getElementById('app').getBoundingClientRect().width,
        isScrolling: scrollWidth > clientWidth || scrollHeight > clientHeight,
      };
    });
    // The middle of the button at the scale 800 / 1024
    await page.tap(520, 450);
    await page.waitUntil(() => document.querySelector('main button').innerText.trim() !== 'Zakończ');
    return {
      view: viewAfterResize,
      label: await page.read(() => document.querySelector('main button').innerText.trim()),
    };
  });
  assert.deepEqual(view, { windowWidth: 800, zoom: 1, pageWidth: 800, isScrolling: false });
  assert.equal(label, 'Na pewno?');
});

function withWorkout(changes) {
  return { ...RUNNING, workout: { ...RUNNING.workout, ...changes } };
}

function titleFor(status) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readTitle();
  });
}

function kilometerMarkerFor(distance_m) {
  return openPage([withWorkout({ distance_m })], async (page) => {
    await page.reply(1);
    return page.window.readKilometerMarker();
  });
}

function numbersFor(status) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readNumbers();
  });
}

function numbersAndWifiLabelFor(status) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return { numbers: page.window.readNumbers(), wifiLabel: page.window.readWifiLabel() };
  });
}

function layoutIn(windowSize) {
  return openPage([RUNNING], async (page) => {
    await page.reply(1);
    return page.window.readLayout();
  }, { windowSize });
}

function openPage(replies, runScenario, options = {}) {
  const installers = [
    installNumberReaders,
    installKilometerMarkerReader,
    installWifiLabelReader,
    installTitleReaders,
    installEndButtonControls,
    installLayoutReader,
  ];
  const helpers = [boxOf, findNumber, visibleNumbers, findEndButton, isVisible, shownText];
  const beforeLoad = pageSetup(helpers, installers);
  return withTabletPage({ replies, beforeLoad, ...options }, runScenario);
}

// Runs runSteps once the workout screen is drawn
function openMobilePage(options, runSteps) {
  return withMobileTabletPage({ status: RUNNING, ...options }, async (page) => {
    await page.waitUntil(() => document.querySelector('main button') !== null);
    return runSteps(page);
  });
}

function endButtonSetup(installers = []) {
  return pageSetup([boxOf, findEndButton, isVisible, shownText], [...installers, installEndButtonControls]);
}

// Compares only the expected labels, so a test names just the numbers it is about
function assertNumbers(numbers, expected, message = 'numbers on the page') {
  const compared = Object.keys(expected).map((label) => [label, numbers[label]]);
  assert.deepEqual(Object.fromEntries(compared), expected, message);
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. Scenarios run in the browser too and cannot reach the functions of this file, so the
// installers put the readers on the window.

function installNumberReaders() {
  window.readNumbers = () => Object.fromEntries(visibleNumbers()
    .map((element) => [element.getAttribute('aria-label'), shownText(element)]));

  window.readNumberColor = (label) => {
    const number = findNumber(label);
    // The color can be set on an element inside the labeled one
    const innermost = [number, ...number.querySelectorAll('*')]
      .filter((element) => element.textContent.trim() === number.textContent.trim())
      .at(-1);
    return getComputedStyle(innermost).color;
  };

  window.readNumberBox = (label) => boxOf(findNumber(label));
}

// The marker has no text or role, so its parts are found by class: a .kilometer-square for each full
// kilometer and a .kilometer-progress frame, whose only child is the filled part
function installKilometerMarkerReader() {
  window.readKilometerMarker = () => {
    const distance = findNumber('Dystans');
    const frame = distance.querySelector('.kilometer-progress');
    if (!frame?.firstElementChild) throw new Error('The distance has no .kilometer-progress with a filled part');
    const filledWidth = frame.firstElementChild.getBoundingClientRect().width;
    return {
      squareWidths: [...distance.querySelectorAll('.kilometer-square')]
        .map((square) => square.getBoundingClientRect().width),
      // clientWidth leaves out the border of the frame
      progressPercent: Math.round((filledWidth / frame.clientWidth) * 100),
    };
  };
}

function installWifiLabelReader() {
  window.readWifiLabel = () =>
    document.querySelector('[aria-label^="Wi-Fi"]')?.getAttribute('aria-label') ?? '';
}

function installTitleReaders() {
  window.readTitle = () => shownText(document.querySelector('h1'));

  window.readTitleLayout = () => {
    const title = document.querySelector('h1');
    const { left, right, height } = title.getBoundingClientRect();
    const { overflowX, fontSize } = getComputedStyle(title);
    return {
      // Text that is not clipped can stick out of a box that is narrow enough
      end: overflowX === 'visible' ? Math.max(right, left + title.scrollWidth) : right,
      // Wi-Fi is the first indicator
      indicatorsStart: document.querySelector('[aria-label^="Wi-Fi"]').getBoundingClientRect().left,
      height,
      fontSize: parseFloat(fontSize),
    };
  };
}

function installEndButtonControls() {
  window.tapEndButton = () => findEndButton().click();

  // null when the page does not show the button
  window.readEndButtonLabel = () => {
    const button = document.querySelector('main .end-button');
    return button && isVisible(button) ? shownText(button) : null;
  };

  window.readEndButtonBackground = () => getComputedStyle(findEndButton()).backgroundColor;

  window.readEndButtonBox = () => boxOf(findEndButton());
}

// Runs before the page's scripts, so it gets the event before their listeners
function blockResizeEvents() {
  window.addEventListener('resize', (event) => event.stopImmediatePropagation());
}

function installLayoutReader() {
  window.readLayout = () => {
    const { scrollWidth, clientWidth, scrollHeight, clientHeight } = document.documentElement;
    return {
      endButton: boxOf(findEndButton()),
      incline: boxOf(findNumber('Nachylenie')),
      speed: boxOf(findNumber('Prędkość')),
      themeSwitch: boxOf(document.querySelector('button[aria-label$=" motyw"]')),
      scrolling: { horizontal: scrollWidth > clientWidth, vertical: scrollHeight > clientHeight },
    };
  };
}

// Its text changes and the workout screen has two buttons, so it is found by class
function findEndButton() {
  const button = document.querySelector('main .end-button');
  if (!button || !isVisible(button)) throw new Error('The workout screen has no end button');
  return button;
}

function findNumber(label) {
  const number = visibleNumbers().find((element) => element.getAttribute('aria-label') === label);
  if (!number) throw new Error(`The page has no number labeled "${label}"`);
  return number;
}

function visibleNumbers() {
  return [...document.querySelectorAll('[role="group"][aria-label]')].filter(isVisible);
}

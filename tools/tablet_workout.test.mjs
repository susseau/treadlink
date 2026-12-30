// Proves the workout screen of the tablet page in components/web_server/web/tablet: its numbers, their
// colors and places, in a headless Chrome with a substituted /api/status. The harness removes its
// temporary directory after each page.
// Run: node --test tools/tablet_workout.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { withTabletPage } from './tablet_harness.mjs';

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
  const statusesWithoutNumbers = {
    idle: withWorkout({
      state: 'idle',
      remaining_s: null,
      duration_s: null,
      distance_m: null,
      step_remaining_s: null,
    }),
    armed: withWorkout({ state: 'armed', remaining_s: 3000, distance_m: 0 }),
    'no workout field': withoutWorkout,
  };
  for (const [name, status] of Object.entries(statusesWithoutNumbers)) {
    const shown = await openPage([status], async (page) => {
      await page.reply(1);
      return { numbers: page.window.readNumbers(), wifiLabel: page.window.readWifiLabel() };
    });
    assert.deepEqual(shown, { numbers: {}, wifiLabel: 'Wi-Fi: połączone' }, name);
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

function withWorkout(changes) {
  return { ...RUNNING, workout: { ...RUNNING.workout, ...changes } };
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

function openPage(replies, runScenario) {
  // The harness puts beforeLoad into the page as source code, so its functions are joined as text
  const helpers = [findNumber, visibleNumbers, shownText];
  const beforeLoad = `() => {
${[installNumberReaders, installKilometerMarkerReader, installWifiLabelReader, ...helpers].join('\n')}
installNumberReaders();
installKilometerMarkerReader();
installWifiLabelReader();
}`;
  return withTabletPage({ replies, beforeLoad }, runScenario);
}

// Compares only the expected labels, so a test names just the numbers it is about
function assertNumbers(numbers, expected, message = 'numbers on the page') {
  const compared = Object.keys(expected).map((label) => [label, numbers[label]]);
  assert.deepEqual(Object.fromEntries(compared), expected, message);
}

function assertBox(box, expected, label) {
  for (const [side, value] of Object.entries(expected)) {
    const isClose = Math.abs(box[side] - value) <= 1;
    assert.ok(isClose, `${label}: ${side} is ${box[side]} px instead of ${value} px`);
  }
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

  window.readNumberBox = (label) => {
    const { x, y, width, height } = findNumber(label).getBoundingClientRect();
    return { x, y, width, height };
  };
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

function findNumber(label) {
  const number = visibleNumbers().find((element) => element.getAttribute('aria-label') === label);
  if (!number) throw new Error(`The page has no number labeled "${label}"`);
  return number;
}

function visibleNumbers() {
  return [...document.querySelectorAll('[role="group"][aria-label]')].filter((element) =>
    element.checkVisibility({ visibilityProperty: true, opacityProperty: true }));
}

// innerText puts line breaks between the items of a flex row
function shownText(element) {
  return element.innerText.trim().replace(/\s+/g, ' ');
}

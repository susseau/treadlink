// Proves that the tablet page in components/web_server/web/tablet takes Barlow and Barlow Condensed from
// the device, that the workout numbers fit with them and have digits of one width, and that the page works
// without them, in a headless Chrome with a substituted /api/status. The harness removes its temporary
// directory after each page.
// Run: node --test tools/tablet_fonts.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { pageSetup, withTabletPage } from './tablet_harness.mjs';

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
    name: 'Żółć',
    remaining_s: 1722,
    duration_s: 3000,
    distance_m: 2950,
    step_remaining_s: 45,
  },
};
const FONT_FILES = [
  'fonts/barlow-condensed-latin-600.woff2',
  'fonts/barlow-latin-500.woff2',
  'fonts/barlow-latin-600.woff2',
  'fonts/barlow-latin-ext-500.woff2',
  'fonts/barlow-latin-ext-600.woff2',
];

test('strona ładuje pięć czcionek z urządzenia', async () => {
  const { fonts, sources } = await openPage({ replies: [RUNNING] }, async (page) => {
    await page.reply(1);
    return { fonts: await page.window.loadFonts(), sources: page.window.readFontSources() };
  });
  assert.deepEqual(fonts, [
    { family: 'Barlow', weight: '500', status: 'loaded' },
    { family: 'Barlow', weight: '600', status: 'loaded' },
    { family: 'Barlow', weight: '500', status: 'loaded' },
    { family: 'Barlow', weight: '600', status: 'loaded' },
    { family: 'Barlow Condensed', weight: '600', status: 'loaded' },
  ]);
  assert.deepEqual(sources, FONT_FILES.map((file) => `/${file}`));
});

test('liczby są w Barlow Condensed, teksty w Barlow', async () => {
  const families = await openPage({ replies: [RUNNING] }, async (page) => {
    await page.reply(1);
    page.setClock('18:42');
    await page.wait(1100);
    return {
      heartRate: page.window.readFontFamily('142'),
      clock: page.window.readFontFamily('18:42'),
      title: page.window.readFontFamily('Żółć'),
      unit: page.window.readFontFamily('km/h'),
      endButton: page.window.readFontFamily('Zakończ'),
    };
  });
  assert.deepEqual(families, {
    heartRate: 'Barlow Condensed',
    clock: 'Barlow Condensed',
    title: 'Barlow',
    unit: 'Barlow',
    endButton: 'Barlow',
  });
});

test('pas liczb mieści się przy najdłuższym treningu', async () => {
  const workout = { ...RUNNING.workout, duration_s: 7200, remaining_s: 600, distance_m: 29990 };
  const status = { ...RUNNING, speed_kmh: 5.8, workout };
  const boxes = await openPage({ replies: [status] }, async (page) => {
    await page.reply(1);
    await page.window.requireFonts();
    return ['Od startu', 'Do końca treningu', 'Dystans', 'Tempo']
      .map((label) => ({ label, ...page.window.readNumberBox(label) }));
  });
  const fromLeft = boxes.toSorted((one, other) => one.left - other.left);
  assert.ok(fromLeft[0].left >= 32, `the strip starts at ${fromLeft[0].left} px, before 32 px`);
  assert.ok(fromLeft.at(-1).right <= 992, `the strip ends at ${fromLeft.at(-1).right} px, after 992 px`);
  fromLeft.slice(1).forEach(({ label, left }, index) => {
    const gap = left - fromLeft[index].right;
    assert.ok(gap >= 16, `"${label}" starts ${gap} px after "${fromLeft[index].label}"`);
  });
  // Text broken into two lines would make its part narrower and hide the lack of room
  fromLeft.forEach(({ label, height }) => {
    assert.ok(height <= 48, `"${label}" is ${height} px high, more than the 48 px of the strip`);
  });
});

test('długa faza nie nachodzi na prędkość', async () => {
  const sixCharacters = await longStepLayout(7199);
  assert.equal(sixCharacters.text, '119:59');
  assert.ok(sixCharacters.right < 812, `119:59 ends at ${sixCharacters.right} px, not before 812 px`);

  const fiveCharacters = await longStepLayout(5999);
  const { right, speedIconLeft, speedUnitLeft } = fiveCharacters;
  assert.equal(fiveCharacters.text, '99:59');
  assert.equal(fiveCharacters.fontSize, '160px');
  assert.ok(right <= speedIconLeft, `99:59 ends at ${right} px, after the icon at ${speedIconLeft} px`);
  assert.ok(right <= speedUnitLeft, `99:59 ends at ${right} px, after the unit at ${speedUnitLeft} px`);
});

test('długa faza jest mniejsza i zostaje na środku wysokości pola', async () => {
  const { fontSize, middle } = await longStepLayout(7199);
  assert.equal(fontSize, '104px');
  // The box is 128 px high and starts 384 px from the top of the page
  assert.ok(Math.abs(middle - 448) <= 1, `the middle of 119:59 is at ${middle} px, not at 448 px`);
});

test('cyfry mają stałą szerokość', async () => {
  // The times of a finished workout stand still, so their texts are known after the wait
  const finished = { ...RUNNING, workout: { ...RUNNING.workout, state: 'finished' } };
  const widths = await openPage({ replies: [finished] }, async (page) => {
    await page.reply(1);
    page.setClock('18:42');
    await page.wait(1100);
    await page.window.requireFonts();
    return {
      heartRate: page.window.readDigitWidths('142'),
      stepRemaining: page.window.readDigitWidths('0:45'),
      strip: page.window.readDigitWidths('28:42'),
      corner: page.window.readDigitWidths('9,4'),
      clock: page.window.readDigitWidths('18:42'),
    };
  });
  Object.entries(widths).forEach(([place, [zeros, ...others]]) => {
    assert.ok(zeros > 0, `${place}: 00:00 has no width`);
    assert.deepEqual(others, Array(9).fill(zeros), `${place}: widths of 11:11 to 99:99 differ from 00:00`);
  });
});

test('brak plików czcionek nie psuje strony', async () => {
  const options = { replies: [RUNNING], missingFiles: FONT_FILES };
  const shown = await openPage(options, async (page) => {
    await page.reply(1);
    await page.wait(500);
    const statuses = [...page.window.document.fonts].map(({ status }) => status);
    return {
      isHeartRateVisible: page.window.isTextVisible('142'),
      isTitleVisible: page.window.isTextVisible('Żółć'),
      // The browser does not ask for a font that no text uses
      usedFontStatuses: [...new Set(statuses)].filter((status) => status !== 'unloaded'),
    };
  });
  assert.deepEqual(shown, {
    isHeartRateVisible: true,
    isTitleVisible: true,
    usedFontStatuses: ['error'],
  });
});

function longStepLayout(seconds) {
  const workout = {
    ...RUNNING.workout,
    duration_s: seconds,
    remaining_s: seconds,
    step_remaining_s: seconds,
  };
  return openPage({ replies: [{ ...RUNNING, speed_kmh: 16, workout }] }, async (page) => {
    await page.reply(1);
    await page.window.requireFonts();
    return page.window.readStepLayout();
  });
}

function openPage(options, runScenario) {
  const installers = [installFontLoaders, installFontSourceReader, installTextReaders, installLayoutReaders];
  const helpers = [textBox, findNumber, findInnermost, isVisible];
  const beforeLoad = pageSetup(helpers, installers);
  return withTabletPage({ ...options, beforeLoad }, runScenario);
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. Scenarios run in the browser too and cannot reach the functions of this file, so the
// installers put the readers on the window.

function installFontLoaders() {
  // The browser downloads only the fonts in use, so each one is asked for with a text that needs it
  const FONT_USES = [
    ['500 22px "Barlow"', 'a'],
    ['600 22px "Barlow"', 'a'],
    ['500 22px "Barlow"', 'ł'],
    ['600 22px "Barlow"', 'ł'],
    ['600 22px "Barlow Condensed"', '1'],
  ];

  window.loadFonts = async () => {
    const loaded = await Promise.all(FONT_USES.map(([font, text]) => document.fonts.load(font, text)));
    // The set shows when one file serves two uses
    return [...new Set(loaded.flat())].map(({ family, weight, status }) =>
      ({ family: family.replaceAll(/["']/g, ''), weight, status }));
  };

  // Sizes measured with a substitute font would prove nothing
  window.requireFonts = async () => {
    const fonts = await window.loadFonts();
    if (fonts.length !== FONT_USES.length) {
      throw new Error(`The page has ${fonts.length} of the ${FONT_USES.length} fonts`);
    }
  };
}

function installFontSourceReader() {
  // Addresses from all @font-face rules; a local() source stays as it is, so that a test shows it
  window.readFontSources = () => [...document.styleSheets]
    .flatMap((sheet) => [...sheet.cssRules]
      .filter((rule) => rule instanceof CSSFontFaceRule)
      .flatMap((rule) => rule.style.getPropertyValue('src').match(/(?:url|local)\([^)]*\)/g))
      .map((source) => {
        const address = source.match(/^url\(["']?([^"')]+)["']?\)$/)?.[1];
        return address ? new URL(address, sheet.href).pathname : source;
      }))
    .sort();
}

function installTextReaders() {
  window.readFontFamily = (text) => {
    const [firstFamily] = getComputedStyle(findInnermost(document.body, text)).fontFamily.split(',');
    return firstFamily.replaceAll(/["']/g, '').trim();
  };

  window.isTextVisible = (text) => {
    const { width, height } = findInnermost(document.body, text).getBoundingClientRect();
    return width > 0 && height > 0;
  };
}

function installLayoutReaders() {
  window.readNumberBox = (label) => {
    const { left, right, height } = findNumber(label).getBoundingClientRect();
    return { left, right, height };
  };

  window.readStepLayout = () => {
    const step = findNumber('Do końca fazy');
    const text = step.textContent.trim();
    const { top, bottom, right } = textBox(step);
    const speed = findNumber('Prędkość');
    return {
      text,
      right,
      middle: (top + bottom) / 2,
      fontSize: getComputedStyle(findInnermost(step, text)).fontSize,
      speedIconLeft: speed.querySelector('svg').getBoundingClientRect().left,
      speedUnitLeft: findInnermost(speed, 'km/h').getBoundingClientRect().left,
    };
  };

  // Widths of 00:00, 11:11 and so on to 99:99, each in a copy of the element that shows the text
  window.readDigitWidths = (text) => {
    const element = findInnermost(document.body, text);
    return Array.from({ length: 10 }, (_, digit) => {
      const copy = element.cloneNode();
      copy.textContent = `${digit}${digit}:${digit}${digit}`;
      element.after(copy);
      const { width } = textBox(copy);
      copy.remove();
      return width;
    });
  };
}

// The element itself can be larger than its text
function textBox(element) {
  const range = document.createRange();
  range.selectNodeContents(element);
  return range.getBoundingClientRect();
}

function findNumber(label) {
  const number = document.querySelector(`[role="group"][aria-label="${label}"]`);
  if (!number || !isVisible(number)) throw new Error(`The page has no number labeled "${label}"`);
  return number;
}

// The styles can be set on an element inside the one that is found first
function findInnermost(root, text) {
  const element = [root, ...root.querySelectorAll('*')]
    .filter((candidate) => candidate.textContent.trim() === text && isVisible(candidate))
    .at(-1);
  if (!element) throw new Error(`The page does not show "${text}"`);
  return element;
}

function isVisible(element) {
  return element.checkVisibility({ visibilityProperty: true, opacityProperty: true });
}

// Opens the workout screen of the tablet page with a substituted status, plan and rows of the device, and
// reads its chart, its big numbers and the button that swaps them, for the tests of the chart.
import assert from 'node:assert/strict';
import { assertBox, boxOf, isVisible, pageSetup, shownText, withTabletPage } from './tablet_harness.mjs';

export const WORKOUT_ID = '00000000000000aa';
export const STEPS = [
  { hr_low: 115, hr_high: 138, duration_s: 420, kind: 'warmup', usual_speed_kmh: 6.5 },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval', usual_speed_kmh: 9.4 },
  { hr_low: 115, hr_high: 138, duration_s: 180, kind: 'recovery', usual_speed_kmh: 6.5 },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval', usual_speed_kmh: 9.4 },
  { hr_low: 115, hr_high: 138, duration_s: 180, kind: 'recovery', usual_speed_kmh: 6.5 },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval', usual_speed_kmh: 9.4 },
  { hr_low: 115, hr_high: 138, duration_s: 600, kind: 'cooldown', usual_speed_kmh: 6.5 },
];
export const PLAN = { id: WORKOUT_ID, speed_min_kmh: 1.6, speed_max_kmh: 11, steps: STEPS };
// Step 4 starts 1080 s after the start and the present moment is 1278 s after it
export const RUNNING_IN_STEP_4 = {
  wifi_state: 'connected',
  treadmill_connected: true,
  reconnecting: false,
  garmin_connected: true,
  hr_bpm: 143,
  speed_kmh: 9.4,
  incline_pct: 1,
  belt_stopped: false,
  workout: {
    id: WORKOUT_ID,
    state: 'running',
    step: 4,
    step_count: 7,
    remaining_s: 1542,
    duration_s: 2820,
    distance_m: 2950,
    step_remaining_s: 282,
    trace_rows: 0,
  },
};
export const TWO_ROWS = traceOf('1100,130,9.4', '1180,143,9.4');
// The rows of TWO_ROWS and then the present moment
export const LINE_OF_TWO_ROWS = [{ x: 137, y: 240 }, { x: 255, y: 191 }, { x: 398, y: 191 }];

// The answer of /api/workout/trace with the columns that the chart reads
export function traceOf(...rows) {
  return { text: `${['t_s,hr_bpm,speed_kmh', ...rows].join('\n')}\n` };
}

export function withWorkout(changes) {
  return { ...RUNNING_IN_STEP_4, workout: { ...RUNNING_IN_STEP_4.workout, ...changes } };
}

// trace_rows is how many rows the device has recorded up to this status
export function withTraceRows(trace_rows) {
  return withWorkout({ trace_rows });
}

export function descriptionFor(status, { steps = STEPS, traceReplies = ['error'] } = {}) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readDescription();
  }, { planReplies: [{ ...PLAN, steps }], traceReplies });
}

export function openPage(replies, runScenario, options = {}) {
  const helpers = [
    boxOf, isVisible, shownText, visibleParts, boxInWorkout, pointInWorkout, pointsOf, centerOf, drawnTexts,
    drawnLines, findSwapButton,
  ];
  const installers = [
    installChartReader, installDescriptionReader, installNumberReader, installScreenReader, installSwapControls,
    installFontLoader, installLayerReader, installWarningCounter,
  ];
  const beforeLoad = pageSetup(helpers, installers);
  return withTabletPage({ replies, planReplies: [PLAN], beforeLoad, ...options }, runScenario);
}

export function textsOf(parts) {
  return parts.map(({ text }) => text);
}

// Compares the points in order, to within 1 px
export function assertPoints(points, expected, label) {
  assert.equal(points.length, expected.length, `${label}: ${JSON.stringify(points)}`);
  expected.forEach((point, index) => assertBox(points[index], point, `${label}, point ${index + 1}`));
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. The parts of the chart have no role or label, so they are found by class. Every place is
// counted from the corner of main.workout, like in the design.

function installChartReader() {
  window.readChart = () => ({
    bands: visibleParts('.phase-band-active').map((band) => ({
      box: boxInWorkout(band),
      color: getComputedStyle(band).fill,
    })),
    lines: drawnLines('polyline.main-line'),
    dots: visibleParts('circle.now-dot').map((dot) => ({
      center: centerOf(dot),
      color: getComputedStyle(dot).fill,
    })),
  });
}

// The neighbours go from the left, the ticks and labels of the ruler from the right, where the phase ends
function installDescriptionReader() {
  window.readDescription = () => ({
    neighbourBands: visibleParts('.phase-band:not(.phase-band-active)')
      .map((band) => ({ box: boxInWorkout(band), color: getComputedStyle(band).fill }))
      .sort((one, other) => one.box.x - other.box.x),
    name: drawnTexts('.phase-name').map(({ text }) => text).join(' '),
    nameBox: drawnTexts('.phase-name')[0]?.box,
    targetRanges: drawnTexts('.target-range'),
    next: {
      high: drawnTexts('.next-high'),
      low: drawnTexts('.next-low'),
      duration: drawnTexts('.next-duration'),
    },
    ticks: visibleParts('.ruler-tick').map(boxInWorkout).sort((one, other) => other.x - one.x),
    labels: drawnTexts('.ruler-label').sort((one, other) => other.box.x - one.box.x),
    averageLines: visibleParts('.average-line').map(boxInWorkout),
    averageLabels: drawnTexts('.average-label'),
    thinLines: drawnLines('polyline.thin-line'),
  });
}

// The kinds of the parts from the lowest one, each where its first part is drawn
function installLayerReader() {
  window.readLayers = () => {
    const kinds = ['phase-band', 'ruler-tick', 'thin-line', 'average-line', 'main-line', 'now-dot', 'phase-name'];
    const parts = [...document.querySelectorAll('.phase-chart *')];
    const drawnKinds = parts.map(({ classList }) => kinds.find((kind) => classList.contains(kind)));
    return [...new Set(drawnKinds.filter(Boolean))];
  };
}

function installNumberReader() {
  window.readNumber = (label) => {
    const [number] = visibleParts(`[role="group"][aria-label="${label}"]`);
    if (!number) throw new Error(`The page has no number labeled "${label}"`);
    // The box of a big number is wider than its text
    const text = document.createRange();
    text.selectNodeContents(number);
    return {
      text: shownText(number),
      box: boxInWorkout(number),
      textBox: boxInWorkout(text),
      color: getComputedStyle(number).color,
    };
  };
}

function installScreenReader() {
  window.readScreen = () => ({
    heartRate: window.readNumber('Tętno'),
    pace: window.readNumber('Tempo'),
    ...window.readChart(),
    ...window.readDescription(),
  });
}

function installSwapControls() {
  window.tapSwapButton = () => findSwapButton().click();

  // Like a finger, reaches only the topmost element at this place
  window.touchInWorkout = (x, y) => {
    const workout = boxOf(document.querySelector('main.workout'));
    document.elementFromPoint(workout.x + x, workout.y + y)?.click();
  };

  window.readSwapButtonBox = () => boxInWorkout(findSwapButton());

  window.readSwapIconBox = () => {
    const icon = findSwapButton().querySelector('svg');
    if (!icon || !isVisible(icon)) throw new Error('The button "Zamień tętno i tempo" has no icon');
    return boxInWorkout(icon);
  };
}

// A font that comes between two readings, or after the only one, would change the width of a text
function installFontLoader() {
  window.loadFonts = () => Promise.all([...document.fonts].map((font) => font.load()));
}

function installWarningCounter() {
  let warningCount = 0;
  console.warn = () => { warningCount += 1; };
  window.countWarnings = () => warningCount;
}

function findSwapButton() {
  const [button] = visibleParts('main button[aria-label="Zamień tętno i tempo"]');
  if (!button) throw new Error('The page has no button "Zamień tętno i tempo"');
  return button;
}

function visibleParts(selector) {
  return [...document.querySelectorAll(selector)].filter(isVisible);
}

// An SVG text has no innerText, which shownText reads
function drawnTexts(selector) {
  return visibleParts(selector).map((element) => ({
    text: element.textContent.trim().replace(/\s+/g, ' '),
    box: boxInWorkout(element),
  }));
}

function drawnLines(selector) {
  return visibleParts(selector).map((line) => ({
    points: pointsOf(line),
    color: getComputedStyle(line).stroke,
  }));
}

// Takes a Range too
function boxInWorkout(element) {
  const box = boxOf(element);
  const workout = boxOf(document.querySelector('main.workout'));
  return { ...box, x: box.x - workout.x, y: box.y - workout.y };
}

function pointsOf(line) {
  const { points } = line;
  return Array.from({ length: points.numberOfItems }, (_, index) => {
    const { x, y } = points.getItem(index);
    return pointInWorkout(line, x, y);
  });
}

function centerOf(circle) {
  return pointInWorkout(circle, circle.cx.baseVal.value, circle.cy.baseVal.value);
}

// x and y are in the units of the drawing, which need not be the pixels of the page
function pointInWorkout(shape, x, y) {
  const onPage = new DOMPoint(x, y).matrixTransform(shape.getScreenCTM());
  const workout = boxOf(document.querySelector('main.workout'));
  return { x: onPage.x - workout.x, y: onPage.y - workout.y };
}

// Proves the chart of the current phase on the workout screen in components/web_server/web/tablet: the
// band of the target heart rate, the heart rate line drawn from the rows of the device, the dot of the
// present moment, and when the page asks the device for the rows, in a headless Chrome with a substituted
// /api/status, /api/workout/plan and /api/workout/trace. The harness removes its temporary directory
// after each page.
// Run: node --test tools/tablet_phase_chart.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { assertBox, boxOf, isVisible, late, pageSetup, shownText, withTabletPage } from './tablet_harness.mjs';

const WORKOUT_ID = '00000000000000aa';
const NEXT_WORKOUT_ID = '00000000000000bb';
const STEPS = [
  { hr_low: 115, hr_high: 138, duration_s: 420, kind: 'warmup' },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval' },
  { hr_low: 115, hr_high: 138, duration_s: 180, kind: 'recovery' },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval' },
  { hr_low: 115, hr_high: 138, duration_s: 180, kind: 'recovery' },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval' },
  { hr_low: 115, hr_high: 138, duration_s: 600, kind: 'cooldown' },
];
const PLAN = { id: WORKOUT_ID, steps: STEPS };
const NEXT_PLAN = { id: NEXT_WORKOUT_ID, steps: STEPS };
// Step 4 starts 1080 s after the start and the present moment is 1278 s after it
const RUNNING_IN_STEP_4 = {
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
const TWO_ROWS = traceOf('1100,130,9.4', '1180,143,9.4');
// The rows of TWO_ROWS and then the present moment
const LINE_OF_TWO_ROWS = [{ x: 137, y: 240 }, { x: 255, y: 191 }, { x: 398, y: 191 }];

const TARGET_BAND = 'rgb(195, 224, 221)';
const HEART_RATE = 'rgb(207, 63, 27)';

test('pasmo celu bieżącej fazy', async () => {
  const { bands } = await chartFor(RUNNING_IN_STEP_4);
  assert.equal(bands.length, 1, 'the page has no .phase-band-active');
  assertBox(bands[0].box, { x: 108, y: 172, width: 704, height: 38 }, 'active band');
  assert.equal(bands[0].color, TARGET_BAND);
});

test('linia tętna idzie z przebiegu', async () => {
  const { lines, dots } = await chartFor(withTraceRows(2), [TWO_ROWS]);
  assert.equal(lines.length, 1);
  assertPoints(lines[0].points, LINE_OF_TWO_ROWS, 'line');
  assert.equal(lines[0].color, HEART_RATE);
  assert.equal(dots.length, 1);
  assertPoints([dots[0].center], [{ x: 398, y: 191 }], 'dot');
  assert.equal(dots[0].color, HEART_RATE);
});

test('brak tętna przerywa linię', async () => {
  const rows = traceOf('1100,130,9.4', '1105,130,9.4', '1110,0,9.4', '1115,140,9.4', '1120,140,9.4');
  const { lines, dots } = await chartFor(withTraceRows(5), [rows]);
  assert.equal(lines.length, 2);
  assert.equal(dots.length, 1);
  assertPoints([lines[1].points.at(-1)], [dots[0].center], 'end of line 2');
});

test('bez bieżącego tętna nie ma kropki', async () => {
  const status = { ...withTraceRows(2), hr_bpm: 0 };
  const { lines, dots } = await chartFor(status, [TWO_ROWS]);
  assert.deepEqual(dots, []);
  assert.equal(lines.length, 1);
  assertPoints(lines[0].points, [{ x: 137, y: 240 }, { x: 255, y: 191 }], 'line');
});

test('tętno poza skalą zostaje na krawędzi', async () => {
  const rows = traceOf('1100,70,9.4', '1180,175,9.4');
  const { lines } = await chartFor(withTraceRows(2), [rows]);
  assert.equal(lines.length, 1);
  assertPoints(lines[0].points, [{ x: 137, y: 312 }, { x: 255, y: 146 }, { x: 398, y: 191 }], 'line');
});

test('wykres wraca po odświeżeniu', async () => {
  const { lines } = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    await page.reload();
    await page.reply(1);
    return page.window.readChart();
  }, { traceReplies: [TWO_ROWS] });
  assert.equal(lines.length, 1);
  assertPoints(lines[0].points, LINE_OF_TWO_ROWS, 'line');
});

test('czas po końcu planu nie wydłuża linii', async () => {
  // Step 7 ends 2820 s after the start, so the second row is past the plan
  const finished = withWorkout({
    state: 'finished', step: 7, step_remaining_s: 0, remaining_s: 0, trace_rows: 2,
  });
  const { lines } = await chartFor(finished, [traceOf('2800,120,9.4', '2900,125,9.4')]);
  assert.ok(lines.length > 0, 'the page has no .main-line');
  const largestX = Math.max(...lines.flatMap(({ points }) => points.map(({ x }) => x)));
  assert.ok(Math.abs(largestX - 812) <= 1, `the line reaches ${largestX} px instead of 812 px`);
});

test('przebieg pobiera się po nowym wierszu', async () => {
  const replies = [withTraceRows(1), withTraceRows(1), withTraceRows(2)];
  const requests = await openPage(replies, async (page) => {
    await page.reply(3);
    return page.traceRequests.length;
  }, { traceReplies: [traceOf('1100,130,9.4'), traceOf('1180,143,9.4')] });
  assert.equal(requests, 2);
});

test('tablet dociąga tylko nowe wiersze', async () => {
  const { urls, lines } = await openPage([withTraceRows(2), withTraceRows(3)], async (page) => {
    await page.reply(2);
    return { urls: page.traceRequests.map(({ url }) => url), lines: page.window.readChart().lines };
  }, { traceReplies: [TWO_ROWS, traceOf('1200,138,9.4')] });
  assert.deepEqual(urls, ['/api/workout/trace?from=0', '/api/workout/trace?from=2']);
  assert.equal(lines.length, 1);
  const expected = [{ x: 137, y: 240 }, { x: 255, y: 191 }, { x: 284, y: 210 }, { x: 398, y: 191 }];
  assertPoints(lines[0].points, expected, 'line');
});

test('nowy trening zaczyna przebieg od zera', async () => {
  const replies = [withTraceRows(2), withWorkout({ id: NEXT_WORKOUT_ID, trace_rows: 1 })];
  const { urls, lines } = await openPage(replies, async (page) => {
    await page.reply(2);
    return { urls: page.traceRequests.map(({ url }) => url), lines: page.window.readChart().lines };
  }, { planReplies: [PLAN, NEXT_PLAN], traceReplies: [TWO_ROWS, traceOf('1200,138,9.4')] });
  assert.deepEqual(urls, ['/api/workout/trace?from=0', '/api/workout/trace?from=0']);
  assert.equal(lines.length, 1);
  assertPoints(lines[0].points, [{ x: 284, y: 210 }, { x: 398, y: 191 }], 'line');
});

test('spóźniona odpowiedź starego treningu przepada', async () => {
  const replies = [withTraceRows(2), withWorkout({ id: NEXT_WORKOUT_ID, trace_rows: 1 })];
  const shown = await openPage(replies, async (page) => {
    await page.reply(2);
    const beforeOldAnswer = page.window.readChart().lines;
    while (page.traceRequests[0].endedAt === undefined) await page.wait(10);
    // Time for drawing the old rows, if the page took them
    await page.wait(100);
    const [oldRequest, newRequest] = page.traceRequests;
    return {
      isNewRequestSentBeforeOldEnds: newRequest?.startedAt < oldRequest.endedAt,
      beforeOldAnswer,
      afterOldAnswer: page.window.readChart().lines,
    };
  }, {
    planReplies: [PLAN, NEXT_PLAN],
    traceReplies: [late(TWO_ROWS, 2000), traceOf('1200,138,9.4')],
  });
  assert.equal(shown.isNewRequestSentBeforeOldEnds, true);
  assert.equal(shown.beforeOldAnswer.length, 1);
  assertPoints(shown.beforeOldAnswer[0].points, [{ x: 284, y: 210 }, { x: 398, y: 191 }], 'line');
  assert.deepEqual(shown.afterOldAnswer, shown.beforeOldAnswer);
});

test('wadliwy wiersz nie przesuwa indeksu', async () => {
  const traceReplies = [
    traceOf('1100,130,9.4', '1105,130,9.4'),
    traceOf('1110,x,6.0', '1115,140,6.0'),
    traceOf('1110,140,6.0', '1115,140,6.0'),
  ];
  const { urls, lines } = await openPage([withTraceRows(2), withTraceRows(4)], async (page) => {
    await page.reply(3);
    return { urls: page.traceRequests.map(({ url }) => url), lines: page.window.readChart().lines };
  }, { traceReplies });
  assert.deepEqual(urls, [
    '/api/workout/trace?from=0', '/api/workout/trace?from=2', '/api/workout/trace?from=2',
  ]);
  assert.equal(lines.length, 1);
  assertPoints(lines[0].points, [
    { x: 137, y: 240 }, { x: 145, y: 240 }, { x: 152, y: 202 }, { x: 159, y: 202 }, { x: 398, y: 191 },
  ], 'line');
});

test('bez planu nie ma wykresu', async () => {
  const shown = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    const { bands, lines } = page.window.readChart();
    const withoutPlan = {
      bands: bands.length,
      lines: lines.length,
      heartRate: page.window.readHeartRate(),
      errors: [...page.errors],
    };
    await page.reply(2);
    return { withoutPlan, bandsWithPlan: page.window.readChart().bands.length };
  }, { planReplies: ['error', PLAN], traceReplies: [TWO_ROWS] });
  assert.deepEqual(shown, {
    withoutPlan: { bands: 0, lines: 0, heartRate: '143', errors: [] },
    bandsWithPlan: 1,
  });
});

test('uszkodzony przebieg zostawia pasmo', async () => {
  const shown = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    return {
      // Without a request the missing line would prove nothing
      hasAskedForRows: page.traceRequests.length > 0,
      chart: page.window.readChart(),
      errors: [...page.errors],
    };
  }, { traceReplies: [{ text: '<html>' }] });
  assert.equal(shown.hasAskedForRows, true);
  assert.equal(shown.chart.bands.length, 1);
  assert.deepEqual(linesOfRows(shown.chart), []);
  assert.deepEqual(shown.errors, []);
});

test('wadliwy wiersz odrzuca całą odpowiedź', async () => {
  for (const faultyRow of ['1105,x,6.0', '1105,,6.0', '1105, ,6.0', '1105,130,', '1105,130,Infinity']) {
    const faulty = traceOf('1100,130,9.4', faultyRow, '1110,130,9.4');
    const { afterFaulty, afterSound } = await openPage([withTraceRows(3), withTraceRows(2)], async (page) => {
      await page.reply(1);
      const rejected = page.window.readChart();
      await page.reply(2);
      return { afterFaulty: rejected, afterSound: page.window.readChart() };
    }, { traceReplies: [faulty, TWO_ROWS] });
    assert.deepEqual(linesOfRows(afterFaulty), [], `after "${faultyRow}"`);
    assert.equal(afterSound.lines.length, 1, `after the sound answer that follows "${faultyRow}"`);
    assertPoints(afterSound.lines[0].points, LINE_OF_TWO_ROWS, `line after "${faultyRow}"`);
  }
});

// The answer of /api/workout/trace with the columns that the chart reads
function traceOf(...rows) {
  return { text: `${['t_s,hr_bpm,speed_kmh', ...rows].join('\n')}\n` };
}

function withWorkout(changes) {
  return { ...RUNNING_IN_STEP_4, workout: { ...RUNNING_IN_STEP_4.workout, ...changes } };
}

// The device counts as many rows as all the answers of /api/workout/trace up to this status have
function withTraceRows(trace_rows) {
  return withWorkout({ trace_rows });
}

function chartFor(status, traceReplies = ['error']) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readChart();
  }, { traceReplies });
}

function openPage(replies, runScenario, options = {}) {
  const helpers = [boxOf, isVisible, shownText, visibleParts, boxInWorkout, pointInWorkout, pointsOf, centerOf];
  const beforeLoad = pageSetup(helpers, [installChartReader, installHeartRateReader]);
  return withTabletPage({ replies, planReplies: [PLAN], beforeLoad, ...options }, runScenario);
}

// A line drawn from rows has at least a row and one more point, while the present moment alone has one
function linesOfRows({ lines }) {
  return lines.filter(({ points }) => points.length > 1);
}

// Compares the points in order, to within 1 px
function assertPoints(points, expected, label) {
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
    lines: visibleParts('polyline.main-line').map((line) => ({
      points: pointsOf(line),
      color: getComputedStyle(line).stroke,
    })),
    dots: visibleParts('circle.now-dot').map((dot) => ({
      center: centerOf(dot),
      color: getComputedStyle(dot).fill,
    })),
  });
}

function installHeartRateReader() {
  window.readHeartRate = () => {
    const heartRate = document.querySelector('[role="group"][aria-label="Tętno"]');
    return heartRate && isVisible(heartRate) ? shownText(heartRate) : '';
  };
}

function visibleParts(selector) {
  return [...document.querySelectorAll(selector)].filter(isVisible);
}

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

// Proves the chart of the current phase on the workout screen in components/web_server/web/tablet: the
// bands of the target heart rate with their texts, the time ruler, the heart rate line and the thin pace
// line drawn from the rows of the device, the average of the phase, the dot of the present moment, when the
// page asks the device for the rows, and the touch that swaps the heart rate and the pace in the numbers and
// the lines, in a headless Chrome with a substituted /api/status, /api/workout/plan and /api/workout/trace.
// The harness removes its temporary directory after each page.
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
// The heart rates of TWO_ROWS with a changing pace
const ROWS_WITH_CHANGING_PACE = traceOf('1100,130,6', '1180,143,9.4');

const BIG_NUMBER_BOX = { x: 100, y: 328, width: 392, height: 128 };
const TOP_STRIP_MIDDLE_Y = 106;

const TARGET_BAND = 'rgb(195, 224, 221)';
const NEIGHBOUR_BAND = 'rgb(221, 235, 234)';
const HEART_RATE = 'rgb(207, 63, 27)';
const PACE = 'rgb(83, 97, 102)';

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
  const { urls, lines } = await traceUrlsAndLines([withTraceRows(2), withTraceRows(3)], { traceReplies: [TWO_ROWS, traceOf('1200,138,9.4')] });
  assert.deepEqual(urls, ['/api/workout/trace?from=0', '/api/workout/trace?from=2']);
  assert.equal(lines.length, 1);
  const expected = [{ x: 137, y: 240 }, { x: 255, y: 191 }, { x: 284, y: 210 }, { x: 398, y: 191 }];
  assertPoints(lines[0].points, expected, 'line');
});

test('nowy trening zaczyna przebieg od zera', async () => {
  const replies = [withTraceRows(2), withWorkout({ id: NEXT_WORKOUT_ID, trace_rows: 1 })];
  const { urls, lines } = await traceUrlsAndLines(replies, { planReplies: [PLAN, NEXT_PLAN], traceReplies: [TWO_ROWS, traceOf('1200,138,9.4')] });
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
  const { urls, lines } = await traceUrlsAndLines([withTraceRows(2), withTraceRows(4)], { traceReplies });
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
      heartRate: page.window.readNumber('Tętno').text,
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

test('obok widać sąsiednie fazy', async () => {
  const { neighbourBands, next } = await descriptionFor(RUNNING_IN_STEP_4);
  assert.equal(neighbourBands.length, 2, 'the page has no bands of the neighbours');
  const [previousBand, nextBand] = neighbourBands;
  assertBox(previousBand.box, { x: 0, y: 210, width: 104, height: 86 }, 'previous band');
  assertBox(nextBand.box, { x: 816, y: 210, width: 208, height: 86 }, 'next band');
  assert.deepEqual(neighbourBands.map(({ color }) => color), [NEIGHBOUR_BAND, NEIGHBOUR_BAND]);

  assert.deepEqual(textsOf(next.high), ['138']);
  assert.deepEqual(textsOf(next.low), ['115']);
  assert.deepEqual(textsOf(next.duration), ['3:00']);
  const [high, low, duration] = [next.high[0].box, next.low[0].box, next.duration[0].box];
  for (const box of [high, low, duration]) {
    assert.ok(box.x >= 816 && box.x + box.width <= 1024, `beside the next band: ${JSON.stringify(box)}`);
  }
  // The box of a text is higher than its digits by up to 8 px on each side
  assert.ok(high.y + high.height <= 210 + 8, `138 is not over the band: ${JSON.stringify(high)}`);
  assert.ok(low.y >= 296 - 8, `115 is not under the band: ${JSON.stringify(low)}`);
  const isInBand = duration.y >= 210 && duration.y + duration.height <= 296;
  assert.ok(isInBand, `3:00 is not in the band: ${JSON.stringify(duration)}`);
});

test('krótka sąsiednia faza też sięga krawędzi', async () => {
  const steps = [
    { hr_low: 115, hr_high: 138, duration_s: 60, kind: 'warmup' },
    { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval' },
    { hr_low: 115, hr_high: 138, duration_s: 30, kind: 'cooldown' },
  ];
  const status = withWorkout({
    step: 2, step_count: 3, duration_s: 570, remaining_s: 312, step_remaining_s: 282,
  });
  const { neighbourBands, next } = await descriptionFor(status, { steps });
  assert.equal(neighbourBands.length, 2, 'the page has no bands of the neighbours');
  assertBox(neighbourBands[0].box, { x: 0, width: 104 }, 'previous band');
  assertBox(neighbourBands[1].box, { x: 816, width: 208 }, 'next band');
  assert.deepEqual(textsOf(next.duration), ['0:30']);
  assertBox({ middle: middleX(next.duration[0].box) }, { middle: 920 }, '0:30');
});

test('pierwsza i ostatnia faza mają jednego sąsiada', async () => {
  const first = await descriptionFor(withWorkout({ step: 1, remaining_s: 2622, step_remaining_s: 222 }));
  assert.equal(first.neighbourBands.length, 1);
  assertBox(first.neighbourBands[0].box, { x: 816, width: 208 }, 'the only neighbour of step 1');

  const last = await descriptionFor(withWorkout({ step: 7, remaining_s: 300, step_remaining_s: 300 }));
  assert.equal(last.neighbourBands.length, 1);
  assertBox(last.neighbourBands[0].box, { x: 0, width: 104 }, 'the only neighbour of step 7');
  assert.deepEqual(last.next, { high: [], low: [], duration: [] });
});

test('nazwa liczy biegi w całym planie', async () => {
  const inStep5 = withWorkout({ step: 5, remaining_s: 1180, step_remaining_s: 100 });
  const inStep7 = withWorkout({ step: 7, remaining_s: 300, step_remaining_s: 300 });
  const inOnlyRun = withWorkout({ step: 2, step_count: 3, duration_s: 1080, remaining_s: 462 });
  const names = {
    step4: (await descriptionFor(RUNNING_IN_STEP_4)).name,
    step5: (await descriptionFor(inStep5)).name,
    step7: (await descriptionFor(inStep7)).name,
    onlyRun: (await descriptionFor(inOnlyRun, { steps: STEPS.slice(0, 3) })).name,
    withoutKind: (await descriptionFor(RUNNING_IN_STEP_4, {
      steps: STEPS.map((step) => ({ ...step, kind: null })),
    })).name,
  };
  assert.deepEqual(names, {
    step4: 'Bieg 2/3', step5: 'Odpoczynek', step7: 'Schłodzenie', onlyRun: 'Bieg', withoutKind: '',
  });
});

test('granice celu', async () => {
  const { targetRanges } = await descriptionFor(RUNNING_IN_STEP_4);
  assert.deepEqual(textsOf(targetRanges), ['138–148']);
  const { x, width } = targetRanges[0].box;
  assertBox({ end: x + width }, { end: 802 }, '138–148');
});

test('podziałka co minutę', async () => {
  const { ticks, labels } = await descriptionFor(RUNNING_IN_STEP_4);
  assert.equal(ticks.length, 17);
  ticks.forEach((box, index) => {
    assertBox({ middle: middleX(box) }, { middle: 812 - 44 * index }, `tick ${index + 1} from the right`);
  });
  const heights = ticks.map(({ height }) => height);
  const shortestLong = Math.min(...heights.filter((_, index) => index % 2 === 0));
  const longestShort = Math.max(...heights.filter((_, index) => index % 2 === 1));
  assert.ok(shortestLong > longestShort, `heights from the right: ${heights}`);

  assert.deepEqual(textsOf(labels), ['1:00', '2:00', '3:00', '4:00', '5:00', '6:00', '7:00']);
  assertBox({ middle: middleX(labels[0].box) }, { middle: 724 }, '1:00');
});

test('długa faza ma rzadszą podziałkę', async () => {
  const in20Minutes = await descriptionOfOnlyStep({ duration_s: 1200, remaining_s: 900 });
  assert.deepEqual(textsOf(in20Minutes.labels), ['5:00', '10:00', '15:00']);

  const in2Hours = await descriptionOfOnlyStep({ duration_s: 7200, remaining_s: 3600 });
  assert.deepEqual(textsOf(in2Hours.labels), [
    '10:00', '20:00', '30:00', '40:00', '50:00', '60:00', '70:00', '80:00', '90:00', '100:00', '110:00',
  ]);
});

test('średnia fazy', async () => {
  const rows = traceOf('1080,100,9.4', '1100,139,9.4', '1105,0,9.4', '1110,141,9.4');
  const { averageLines, averageLabels } = await descriptionFor(withTraceRows(4), { traceReplies: [rows] });
  assert.deepEqual(textsOf(averageLabels), ['ø 140']);
  assert.equal(averageLines.length, 1);
  const { x, y, width, height } = averageLines[0];
  assertBox({ x, end: x + width, middle: y + height / 2 }, { x: 108, end: 716, middle: 202 }, 'average line');
});

test('bez pomiaru nie ma średniej', async () => {
  const shown = await openPage([withTraceRows(1), withTraceRows(2)], async (page) => {
    await page.reply(1);
    const withStartOnly = page.window.readDescription();
    const mainLines = page.window.readChart().lines.length;
    await page.reply(2);
    return { mainLines, withStartOnly, withMeasurement: page.window.readDescription() };
  }, { traceReplies: [traceOf('1080,100,9.4'), traceOf('1100,139,9.4')] });
  // Without the row on the chart the missing average would prove nothing
  assert.equal(shown.mainLines, 1);
  assert.deepEqual(shown.withStartOnly.averageLines, []);
  assert.deepEqual(shown.withStartOnly.averageLabels, []);
  assert.deepEqual(textsOf(shown.withMeasurement.averageLabels), ['ø 139']);
});

test('cienka linia tempa', async () => {
  const changing = await descriptionFor({ ...withTraceRows(2), speed_kmh: 10 }, {
    traceReplies: [traceOf('1100,130,6', '1180,143,10')],
  });
  assert.equal(changing.thinLines.length, 1);
  assertPoints(changing.thinLines[0].points, [
    { x: 137, y: 296 }, { x: 255, y: 172 }, { x: 398, y: 172 },
  ], 'changing pace');
  assert.equal(changing.thinLines[0].color, PACE);

  const steady = await descriptionFor({ ...withTraceRows(2), speed_kmh: 9 }, {
    traceReplies: [traceOf('1100,130,9', '1180,143,9')],
  });
  assert.equal(steady.thinLines.length, 1);
  assertPoints(steady.thinLines[0].points, [
    { x: 137, y: 234 }, { x: 255, y: 234 }, { x: 398, y: 234 },
  ], 'steady pace');
});

test('opis stoi na miejscach z projektu', async () => {
  const shown = await descriptionFor(withTraceRows(2), { traceReplies: [TWO_ROWS] });
  // The band goes from y 172 to y 210 and the average heart rate is at y 214
  assertBox(shown.nameBox, { x: 118 }, 'name');
  assertNear(shown.nameBox.y, 178, 'top of the name');
  assertNear(shown.targetRanges[0].box.y, 178, 'top of the target range');
  const [minute, halfMinute] = [shown.ticks[2], shown.ticks[1]];
  assertBox(minute, { y: 210, height: 12 }, 'tick of a minute');
  assertBox(halfMinute, { y: 210, height: 6 }, 'tick of half a minute');
  assertNear(shown.labels[0].box.y, 226, 'top of 1:00');

  const average = shown.averageLabels[0].box;
  assertBox({ end: average.x + average.width }, { end: 712 }, 'average');
  assertNear(average.y + average.height, 210, 'bottom of the average');
  for (const { box } of [shown.next.high[0], shown.next.low[0]]) {
    assertBox({ end: box.x + box.width }, { end: 1008 }, 'target of the next phase');
  }
});

test('ważniejsze części wykresu leżą na wierzchu', async () => {
  const layers = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    return page.window.readLayers();
  }, { traceReplies: [TWO_ROWS] });
  assert.deepEqual(layers, [
    'phase-band', 'ruler-tick', 'thin-line', 'average-line', 'main-line', 'now-dot', 'phase-name',
  ]);
});

test('dotknięcie zamienia liczby', async () => {
  const { before, after } = await swapFor(withTraceRows(2));
  assert.equal(before.heartRate.text, '143');
  assertBox(before.heartRate.box, BIG_NUMBER_BOX, 'Tętno before the touch');
  assertPaceIsBig(after, '6:23');
  assert.equal(after.heartRate.text, '143 bpm');
  assertBox({ middle: middleY(after.heartRate.box) }, { middle: TOP_STRIP_MIDDLE_Y }, 'Tętno in the strip');
});

test('dotknięcie każdej z dużych liczb zamienia miary', async () => {
  const { afterLeft, afterRight } = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    // The middle of the heart rate
    page.window.touchInWorkout(296, 392);
    await page.wait(100);
    const swapped = page.window.readScreen();
    // Inside the remaining time of the phase
    page.window.touchInWorkout(728, 392);
    await page.wait(100);
    return { afterLeft: swapped, afterRight: page.window.readScreen() };
  });
  assertPaceIsBig(afterLeft, '6:23');
  assert.equal(afterRight.heartRate.text, '143');
  assertBox(afterRight.heartRate.box, BIG_NUMBER_BOX, 'Tętno after the second touch');
});

test('przycisk zamiany leży nad obiema dużymi liczbami', async () => {
  const { button, icon } = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    return { button: page.window.readSwapButtonBox(), icon: page.window.readSwapIconBox() };
  });
  assertBox(button, { x: 100, y: 328, width: 824, height: 128 }, 'button');
  assertBox(icon, { x: 100, y: 338, width: 24, height: 24 }, 'icon');
});

test('dotknięcie zamienia linie', async () => {
  const { before, after } = await swapFor(withTraceRows(2));
  assert.equal(after.lines.length, 1);
  assertPoints(after.lines[0].points, [
    { x: 137, y: 296 }, { x: 255, y: 172 }, { x: 398, y: 172 },
  ], 'main line');
  assert.equal(after.dots.length, 1);
  assertPoints([after.dots[0].center], [{ x: 398, y: 172 }], 'dot');
  assert.equal(after.thinLines.length, 1);
  assertPoints(after.thinLines[0].points, LINE_OF_TWO_ROWS, 'thin line');

  assert.deepEqual(textsOf(after.targetRanges), ['138–148']);
  assert.deepEqual(textsOf(after.averageLabels), ['ø 137']);
  for (const part of ['bands', 'targetRanges', 'averageLines', 'averageLabels']) {
    assert.deepEqual(after[part], before[part], part);
  }
});

test('każde tempo omija ikonę', async () => {
  for (const { speed_kmh, pace } of [{ speed_kmh: 9.4, pace: '6:23' }, { speed_kmh: 6, pace: '10:00' }]) {
    const { number, icon } = await openPage([{ ...RUNNING_IN_STEP_4, speed_kmh }], async (page) => {
      await page.reply(1);
      await page.window.loadFonts();
      page.window.tapSwapButton();
      await page.wait(100);
      return { number: page.window.readNumber('Tempo'), icon: page.window.readSwapIconBox() };
    });
    assert.equal(number.text, pace);
    const { textBox } = number;
    const isInPlace = textBox.x >= 100 && textBox.x + textBox.width <= 492;
    assert.ok(isInPlace, `${pace} is outside x 100–492: ${JSON.stringify(textBox)}`);
    const places = `${JSON.stringify(textBox)} and ${JSON.stringify(icon)}`;
    assert.equal(areOverlapping(textBox, icon), false, `${pace} runs into the icon: ${places}`);
  }
});

test('drugie dotknięcie wraca', async () => {
  const { before, afterFirst, afterSecond } = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    await page.window.loadFonts();
    const atStart = page.window.readScreen();
    page.window.tapSwapButton();
    await page.wait(100);
    const swapped = page.window.readScreen();
    page.window.tapSwapButton();
    await page.wait(100);
    return { before: atStart, afterFirst: swapped, afterSecond: page.window.readScreen() };
  }, { traceReplies: [ROWS_WITH_CHANGING_PACE] });
  // Without the first swap the same screen would prove nothing
  assertPaceIsBig(afterFirst, '6:23');
  assert.deepEqual(afterSecond, before);
});

test('następny status nie cofa zamiany', async () => {
  const replies = [withTraceRows(2), { ...withTraceRows(2), speed_kmh: 10 }];
  const screen = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapSwapButton();
    await page.reply(2);
    return page.window.readScreen();
  }, { traceReplies: [ROWS_WITH_CHANGING_PACE] });
  assertPaceIsBig(screen, '6:00');
});

test('po odświeżeniu duże jest tętno', async () => {
  const { beforeReload, afterReload } = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    page.window.tapSwapButton();
    await page.wait(100);
    const swapped = page.window.readScreen();
    await page.reload();
    await page.reply(1);
    return { beforeReload: swapped, afterReload: page.window.readScreen() };
  }, { traceReplies: [ROWS_WITH_CHANGING_PACE] });
  assertPaceIsBig(beforeReload, '6:23');
  assert.equal(afterReload.heartRate.text, '143');
  assertBox(afterReload.heartRate.box, BIG_NUMBER_BOX, 'Tętno after the reload');
});

test('zamiana działa po końcu treningu', async () => {
  const { after } = await swapFor(withWorkout({
    state: 'finished', step: 7, step_remaining_s: 0, remaining_s: 0, trace_rows: 2,
  }));
  assertPaceIsBig(after, '6:23');
  assert.equal(after.heartRate.text, '143 bpm');
});

test('stojący pas daje kreskę', async () => {
  const { after } = await swapFor({ ...withTraceRows(2), belt_stopped: true });
  assertPaceIsBig(after, '–');
  assert.equal(after.pace.color, 'rgb(83, 97, 102)');
  assert.equal(after.lines.length, 1);
  assertPoints(after.lines[0].points, [
    { x: 137, y: 217 }, { x: 255, y: 172 }, { x: 398, y: 296 },
  ], 'main line');
  assert.equal(after.dots.length, 1);
  assertPoints([after.dots[0].center], [{ x: 398, y: 296 }], 'dot');
});

// The answer of /api/workout/trace with the columns that the chart reads
function traceOf(...rows) {
  return { text: `${['t_s,hr_bpm,speed_kmh', ...rows].join('\n')}\n` };
}

function withWorkout(changes) {
  return { ...RUNNING_IN_STEP_4, workout: { ...RUNNING_IN_STEP_4.workout, ...changes } };
}

// trace_rows is how many rows the device has recorded up to this status
function withTraceRows(trace_rows) {
  return withWorkout({ trace_rows });
}

function chartFor(status, traceReplies = ['error']) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readChart();
  }, { traceReplies });
}

// What the page asked for and drew up to the third status, which repeats the last of replies
function traceUrlsAndLines(replies, options) {
  return openPage(replies, async (page) => {
    await page.reply(3);
    return { urls: page.traceRequests.map(({ url }) => url), lines: page.window.readChart().lines };
  }, options);
}

function descriptionFor(status, { steps = STEPS, traceReplies = ['error'] } = {}) {
  return openPage([status], async (page) => {
    await page.reply(1);
    return page.window.readDescription();
  }, { planReplies: [{ id: WORKOUT_ID, steps }], traceReplies });
}

// The only step of the plan lasts as long as the whole workout
function descriptionOfOnlyStep({ duration_s, remaining_s }) {
  const steps = [{ hr_low: 138, hr_high: 148, duration_s, kind: 'interval' }];
  const status = withWorkout({
    step: 1, step_count: 1, duration_s, remaining_s, step_remaining_s: remaining_s,
  });
  return descriptionFor(status, { steps });
}

// The screen before and after a touch of the big numbers
function swapFor(status) {
  return openPage([status], async (page) => {
    await page.reply(1);
    await page.window.loadFonts();
    const before = page.window.readScreen();
    page.window.tapSwapButton();
    await page.wait(100);
    return { before, after: page.window.readScreen() };
  }, { traceReplies: [ROWS_WITH_CHANGING_PACE] });
}

function openPage(replies, runScenario, options = {}) {
  const helpers = [
    boxOf, isVisible, shownText, visibleParts, boxInWorkout, pointInWorkout, pointsOf, centerOf, drawnTexts,
    drawnLines, findSwapButton,
  ];
  const installers = [
    installChartReader, installDescriptionReader, installNumberReader, installScreenReader, installSwapControls,
    installFontLoader, installLayerReader,
  ];
  const beforeLoad = pageSetup(helpers, installers);
  return withTabletPage({ replies, planReplies: [PLAN], beforeLoad, ...options }, runScenario);
}

function textsOf(parts) {
  return parts.map(({ text }) => text);
}

function middleX({ x, width }) {
  return x + width / 2;
}

function middleY({ y, height }) {
  return y + height / 2;
}

function areOverlapping(one, other) {
  return one.x < other.x + other.width && other.x < one.x + one.width
    && one.y < other.y + other.height && other.y < one.y + one.height;
}

function assertPaceIsBig({ pace }, text) {
  assert.equal(pace.text, text);
  assertBox(pace.box, BIG_NUMBER_BOX, 'Tempo');
}

// A line drawn from rows has at least a row and one more point, while the present moment alone has one
function linesOfRows({ lines }) {
  return lines.filter(({ points }) => points.length > 1);
}

// The box of a text is higher than its letters by up to 8 px on each side
function assertNear(actual, expected, label) {
  assert.ok(Math.abs(actual - expected) <= 8, `${label} is at y ${actual} instead of ${expected}`);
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

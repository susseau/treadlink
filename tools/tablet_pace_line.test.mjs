// Proves the scale of the thin pace line in the chart of the current phase on the workout screen in
// components/web_server/web/tablet, in a headless Chrome with a substituted /api/status, /api/workout/plan
// and /api/workout/trace. The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_pace_line.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  PLAN, STEPS, assertPoints, descriptionFor, openPage, traceOf, withTraceRows,
} from './tablet_chart_harness.mjs';

const PACE = 'rgb(83, 97, 102)';
const STEPS_WITHOUT_USUAL_SPEED = STEPS.map((step) => ({ ...step, usual_speed_kmh: null }));

test('zwykłe tempo leży w środku pasma', async () => {
  // The first row belongs to the previous phase
  const { thinLines } = await descriptionFor({ ...withTraceRows(3), speed_kmh: 10.4 }, {
    traceReplies: [traceOf('1070,120,8.4', '1100,130,8.4', '1180,143,9.4')],
  });
  assert.equal(thinLines.length, 1);
  assertPoints(thinLines[0].points, [
    { x: 93, y: 210 }, { x: 137, y: 210 }, { x: 255, y: 191 }, { x: 398, y: 172 },
  ], 'pace');
  assert.equal(thinLines[0].color, PACE);
});

test('nowy pomiar nie przesuwa linii', async () => {
  const { before, after } = await openPage([withTraceRows(2), withTraceRows(4)], async (page) => {
    await page.reply(1);
    const withTwoRows = page.window.readDescription().thinLines;
    await page.reply(2);
    return { before: withTwoRows, after: page.window.readDescription().thinLines };
  }, { traceReplies: [traceOf('1100,130,8.4', '1180,143,9.4'), traceOf('1200,143,4', '1210,143,13')] });
  assert.equal(before.length, 1);
  assert.equal(after.length, 1);
  assertPoints(after[0].points, [
    { x: 137, y: 210 }, { x: 255, y: 191 }, { x: 284, y: 292 }, { x: 299, y: 146 }, { x: 398, y: 191 },
  ], 'pace with the new rows');
  assert.deepEqual(after[0].points.slice(0, 2), before[0].points.slice(0, 2));
});

test('odświeżenie nie przesuwa linii', async () => {
  const { before, after } = await openPage([withTraceRows(2)], async (page) => {
    await page.reply(1);
    const beforeReload = page.window.readDescription().thinLines;
    await page.reload();
    await page.reply(1);
    return { before: beforeReload, after: page.window.readDescription().thinLines };
  }, { traceReplies: [traceOf('1100,130,8.4', '1180,143,9.4')] });
  assert.equal(before.length, 1);
  assertPoints(before[0].points, [{ x: 137, y: 210 }, { x: 255, y: 191 }, { x: 398, y: 191 }], 'pace');
  assert.deepEqual(after, before);
});

test('tempo poza skalą zostaje na krawędzi', async () => {
  const { thinLines } = await descriptionFor(withTraceRows(2), {
    traceReplies: [traceOf('1100,130,1.7', '1180,143,13')],
  });
  assert.equal(thinLines.length, 1);
  assertPoints(thinLines[0].points, [{ x: 137, y: 312 }, { x: 255, y: 146 }, { x: 398, y: 191 }], 'pace');
});

test('bez zwykłego tempa skalę dają granice', async () => {
  const { thinLines } = await descriptionFor({ ...withTraceRows(3), speed_kmh: 0 }, {
    steps: STEPS_WITHOUT_USUAL_SPEED,
    traceReplies: [traceOf('1100,130,1.6', '1150,140,6.3', '1180,143,11')],
  });
  assert.equal(thinLines.length, 1);
  assertPoints(thinLines[0].points, [
    { x: 137, y: 296 }, { x: 211, y: 234 }, { x: 255, y: 172 }, { x: 398, y: 312 },
  ], 'pace');
});

test('skala z granic nie zmienia się', async () => {
  const replies = [{ ...withTraceRows(3), speed_kmh: 0 }, { ...withTraceRows(5), speed_kmh: 0 }];
  const { withThreeRows, withFiveRows, afterReload } = await openPage(replies, async (page) => {
    await page.reply(1);
    const firstLines = page.window.readDescription().thinLines;
    await page.reply(2);
    const secondLines = page.window.readDescription().thinLines;
    await page.reload();
    await page.reply(2);
    return {
      withThreeRows: firstLines,
      withFiveRows: secondLines,
      afterReload: page.window.readDescription().thinLines,
    };
  }, {
    planReplies: [{ ...PLAN, steps: STEPS_WITHOUT_USUAL_SPEED }],
    traceReplies: [
      traceOf('1100,130,1.6', '1150,140,6.3', '1180,143,11'),
      traceOf('1200,143,0', '1210,143,13'),
    ],
  });
  assert.equal(withThreeRows.length, 1);
  assertPoints(withThreeRows[0].points, [
    { x: 137, y: 296 }, { x: 211, y: 234 }, { x: 255, y: 172 }, { x: 398, y: 312 },
  ], 'pace with three rows');
  for (const [label, lines] of [['with five rows', withFiveRows], ['after the reload', afterReload]]) {
    assert.equal(lines.length, 1, label);
    assertPoints(lines[0].points, [
      { x: 137, y: 296 }, { x: 211, y: 234 }, { x: 255, y: 172 }, { x: 284, y: 312 }, { x: 299, y: 146 },
      { x: 398, y: 312 },
    ], `pace ${label}`);
  }
});

test('równe granice też dają wykres', async () => {
  const { bands, thinLines } = await openPage([{ ...withTraceRows(3), speed_kmh: 2 }], async (page) => {
    await page.reply(1);
    return { bands: page.window.readChart().bands, thinLines: page.window.readDescription().thinLines };
  }, {
    planReplies: [{ ...PLAN, speed_min_kmh: 2, speed_max_kmh: 2, steps: STEPS_WITHOUT_USUAL_SPEED }],
    traceReplies: [traceOf('1100,130,1.9', '1150,140,2', '1180,143,2.1')],
  });
  assert.equal(bands.length, 1);
  assert.equal(thinLines.length, 1);
  assertPoints(thinLines[0].points, [
    { x: 137, y: 312 }, { x: 211, y: 234 }, { x: 255, y: 146 }, { x: 398, y: 234 },
  ], 'pace');
});

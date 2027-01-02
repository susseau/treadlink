// Proves the scale of the thin pace line in the chart of the current phase on the workout screen in
// components/web_server/web/tablet, in a headless Chrome with a substituted /api/status, /api/workout/plan
// and /api/workout/trace. The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_pace_line.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  STEPS, assertPoints, descriptionFor, openPage, traceOf, withTraceRows,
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

test('cienka linia tempa', async () => {
  const changing = await descriptionFor({ ...withTraceRows(2), speed_kmh: 10 }, {
    steps: STEPS_WITHOUT_USUAL_SPEED,
    traceReplies: [traceOf('1100,130,6', '1180,143,10')],
  });
  assert.equal(changing.thinLines.length, 1);
  assertPoints(changing.thinLines[0].points, [
    { x: 137, y: 296 }, { x: 255, y: 172 }, { x: 398, y: 172 },
  ], 'changing pace');
  assert.equal(changing.thinLines[0].color, PACE);

  const steady = await descriptionFor({ ...withTraceRows(2), speed_kmh: 9 }, {
    steps: STEPS_WITHOUT_USUAL_SPEED,
    traceReplies: [traceOf('1100,130,9', '1180,143,9')],
  });
  assert.equal(steady.thinLines.length, 1);
  assertPoints(steady.thinLines[0].points, [
    { x: 137, y: 234 }, { x: 255, y: 234 }, { x: 398, y: 234 },
  ], 'steady pace');
});

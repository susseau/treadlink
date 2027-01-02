// Proves the scale of the thin pace line in the chart of the current phase on the workout screen in
// components/web_server/web/tablet, in a headless Chrome with a substituted /api/status, /api/workout/plan
// and /api/workout/trace. The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_pace_line.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { assertPoints, descriptionFor, traceOf, withTraceRows } from './tablet_chart_harness.mjs';

const PACE = 'rgb(83, 97, 102)';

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

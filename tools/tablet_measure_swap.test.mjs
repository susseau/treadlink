// Proves the touch that swaps the heart rate and the pace on the workout screen in
// components/web_server/web/tablet: in the big numbers, the strip over them and the lines of the chart, in a
// headless Chrome with a substituted /api/status, /api/workout/plan and /api/workout/trace.
// The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_measure_swap.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  LINE_OF_TWO_ROWS, RUNNING_IN_STEP_4, assertPoints, openPage, textsOf, traceOf, withTraceRows, withWorkout,
} from './tablet_chart_harness.mjs';
import { assertBox } from './tablet_harness.mjs';

// The heart rates of TWO_ROWS with a changing pace
const ROWS_WITH_CHANGING_PACE = traceOf('1100,130,6', '1180,143,9.4');

const BIG_NUMBER_BOX = { x: 100, y: 328, width: 392, height: 128 };
const TOP_STRIP_MIDDLE_Y = 106;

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
    { x: 137, y: 255 }, { x: 255, y: 191 }, { x: 398, y: 191 },
  ], 'main line');
  assert.equal(before.thinLines.length, 1);
  assert.deepEqual(after.lines[0].points, before.thinLines[0].points);
  assert.equal(after.dots.length, 1);
  assertPoints([after.dots[0].center], [{ x: 398, y: 191 }], 'dot');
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
    { x: 137, y: 255 }, { x: 255, y: 191 }, { x: 398, y: 312 },
  ], 'main line');
  assert.equal(after.dots.length, 1);
  assertPoints([after.dots[0].center], [{ x: 398, y: 312 }], 'dot');
});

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

function assertPaceIsBig({ pace }, text) {
  assert.equal(pace.text, text);
  assertBox(pace.box, BIG_NUMBER_BOX, 'Tempo');
}

function middleY({ y, height }) {
  return y + height / 2;
}

function areOverlapping(one, other) {
  return one.x < other.x + other.width && other.x < one.x + one.width
    && one.y < other.y + other.height && other.y < one.y + one.height;
}

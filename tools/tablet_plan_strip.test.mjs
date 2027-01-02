// Proves the plan strip of the workout screen in components/web_server/web/tablet: its blocks, their
// colors and places, the mark of the present moment, and when the page asks the device for the plan, in a
// headless Chrome with a substituted /api/status and /api/workout/plan. The harness removes its temporary
// directory after each page.
// Run: node --test tools/tablet_plan_strip.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { assertBox, boxOf, isVisible, pageSetup, shownText, withTabletPage } from './tablet_harness.mjs';

const WORKOUT_ID = '00000000000000aa';
const OTHER_WORKOUT_ID = '00000000000000bb';
const STEPS = [
  { hr_low: 115, hr_high: 138, duration_s: 420, kind: 'warmup', usual_speed_kmh: null },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval', usual_speed_kmh: null },
  { hr_low: 115, hr_high: 138, duration_s: 180, kind: 'recovery', usual_speed_kmh: null },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval', usual_speed_kmh: null },
  { hr_low: 115, hr_high: 138, duration_s: 180, kind: 'recovery', usual_speed_kmh: null },
  { hr_low: 138, hr_high: 148, duration_s: 480, kind: 'interval', usual_speed_kmh: null },
  { hr_low: 115, hr_high: 138, duration_s: 600, kind: 'cooldown', usual_speed_kmh: null },
];
const PLAN = { id: WORKOUT_ID, speed_min_kmh: 1.6, speed_max_kmh: 11, steps: STEPS };
const RUNNING_IN_STEP_4 = {
  wifi_state: 'connected',
  treadmill_connected: true,
  reconnecting: false,
  garmin_connected: true,
  hr_bpm: 142,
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

const PAST = 'rgb(83, 97, 102)';
const CURRENT = 'rgb(11, 99, 96)';
const CURRENT_FILL = 'rgb(207, 63, 27)';
const FUTURE = 'rgb(195, 224, 221)';

test('pasek pokazuje cały plan', async () => {
  const { boxes, minutes } = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return { boxes: page.window.readBlockBoxes(), minutes: page.window.readMinutes() };
  });
  assert.equal(boxes.length, 7);
  assertBox(boxes[0], { x: 32 }, 'block 1');
  const last = boxes.at(-1);
  assertBox({ end: last.x + last.width }, { end: 992 }, 'block 7');
  assert.equal(minutes, '7 8 3 8 3 8 10');
});

test('biegi są wyższe', async () => {
  const boxes = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return page.window.readBlockBoxes();
  });
  const run = { y: 66, height: 30 };
  const other = { y: 82, height: 14 };
  const expectedBoxes = [other, run, other, run, other, run, other];
  assert.equal(boxes.length, 7);
  expectedBoxes.forEach((expected, index) => assertBox(boxes[index], expected, `block ${index + 1}`));
});

test('minuty stoją w jednej linii pod paskiem', async () => {
  const boxes = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return page.window.readMinutesBoxes();
  });
  assert.equal(boxes.length, 7);
  boxes.forEach((box, index) => assertBox(box, { y: 102 }, `minutes of block ${index + 1}`));
});

test('plan bez rodzajów ma równe bloki', async () => {
  const steps = STEPS.map((step) => ({ ...step, kind: null }));
  const boxes = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return page.window.readBlockBoxes();
  }, { planReplies: [{ ...PLAN, steps }] });
  assert.equal(boxes.length, 7);
  boxes.forEach((box, index) => assertBox(box, { y: 82, height: 14 }, `block ${index + 1}`));
});

test('bieżąca faza jest wypełniona do teraz', async () => {
  const { block, fill, now } = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return {
      block: page.window.readBlockBox(4),
      fill: page.window.readFillBox(4),
      now: page.window.readNowBox(),
    };
  });
  assertBox(block, { x: 402, width: 159 }, 'block 4');
  assertBox(fill, { x: 402, width: 66 }, 'fill of block 4');
  assertBox(now, { x: 466, y: 60, width: 4, height: 40 }, 'now');
});

test('kolory mówią, co za nami', async () => {
  const colors = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return { blocks: page.window.readBlockColors(), fill: page.window.readFillColor(4) };
  });
  assert.deepEqual(colors, {
    blocks: [PAST, PAST, PAST, CURRENT, FUTURE, FUTURE, FUTURE],
    fill: CURRENT_FILL,
  });
});

test('pasek wraca po odświeżeniu', async () => {
  const blocks = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    await page.reload();
    await page.reply(1);
    return page.window.countBlocks();
  });
  assert.equal(blocks, 7);
});

test('plan pobiera się raz na trening', async () => {
  const replies = [
    RUNNING_IN_STEP_4, RUNNING_IN_STEP_4, RUNNING_IN_STEP_4, withWorkout({ id: OTHER_WORKOUT_ID }),
  ];
  const requests = await openPage(replies, async (page) => {
    await page.reply(3);
    const inFirstWorkout = page.planRequests.length;
    await page.reply(4);
    return { inFirstWorkout, afterNextWorkout: page.planRequests.length };
  }, { planReplies: [PLAN, { ...PLAN, id: OTHER_WORKOUT_ID }] });
  assert.deepEqual(requests, { inFirstWorkout: 1, afterNextWorkout: 2 });
});

test('nieudane pobranie planu jest ponawiane', async () => {
  const blocks = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    const afterFailure = page.window.countBlocks();
    await page.reply(2);
    return { afterFailure, afterNextStatus: page.window.countBlocks() };
  }, { planReplies: ['error', PLAN] });
  assert.deepEqual(blocks, { afterFailure: 0, afterNextStatus: 7 });
});

test('kolejne pobranie planu czeka na koniec poprzedniego', async () => {
  const shown = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(2);
    const whilePending = {
      isPending: page.planRequests[0].endedAt === undefined,
      requests: page.planRequests.length,
    };
    // The page gives up the first request after 3 s and a status comes about every second
    await page.reply(5);
    return {
      whilePending,
      afterTimeout: { requests: page.planRequests.length, blocks: page.window.countBlocks() },
    };
  }, { planReplies: ['hang', PLAN] });
  assert.deepEqual(shown, {
    whilePending: { isPending: true, requests: 1 },
    afterTimeout: { requests: 2, blocks: 7 },
  });
});

test('plan nowego treningu czeka na koniec poprzedniego pobrania', async () => {
  const replies = [RUNNING_IN_STEP_4, withWorkout({ id: OTHER_WORKOUT_ID })];
  const shown = await openPage(replies, async (page) => {
    await page.reply(2);
    const whilePending = {
      isPending: page.planRequests[0].endedAt === undefined,
      requests: page.planRequests.length,
      blocks: page.window.countBlocks(),
    };
    // The page gives up the first request after 3 s and a status comes about every second
    await page.reply(5);
    return {
      whilePending,
      afterTimeout: { requests: page.planRequests.length, blocks: page.window.countBlocks() },
    };
  }, { planReplies: ['hang', { ...PLAN, id: OTHER_WORKOUT_ID }] });
  assert.deepEqual(shown, {
    whilePending: { isPending: true, requests: 1, blocks: 0 },
    afterTimeout: { requests: 2, blocks: 7 },
  });
});

test('plan innego treningu nie trafia na pasek', async () => {
  const shown = await openPage([RUNNING_IN_STEP_4], async (page) => {
    await page.reply(1);
    return {
      // Without a request the empty strip would prove nothing
      requests: page.planRequests.length,
      blocks: page.window.countBlocks(),
      errors: page.errors,
    };
  }, { planReplies: [{ ...PLAN, id: OTHER_WORKOUT_ID }] });
  assert.deepEqual(shown, { requests: 1, blocks: 0, errors: [] });
});

test('błędny plan nie trafia na pasek', async () => {
  const planReplies = [
    { ...PLAN, steps: [{ hr_low: 115, hr_high: 138, duration_s: 0, usual_speed_kmh: null }] },
    { ...PLAN, steps: [{ hr_low: 148, hr_high: 138, duration_s: 420, usual_speed_kmh: null }] },
    PLAN,
  ];
  const shown = await openPage([RUNNING_IN_STEP_4], async (page) => {
    const blocks = [];
    for (const number of [1, 2, 3]) {
      await page.reply(number);
      blocks.push(page.window.countBlocks());
    }
    return { blocks, errors: page.errors };
  }, { planReplies });
  assert.deepEqual(shown, { blocks: [0, 0, 7], errors: [] });
});

test('status bez id nie pobiera planu', async () => {
  // JSON leaves out a field that is undefined
  const shown = await openPage([withWorkout({ id: undefined })], async (page) => {
    await page.reply(1);
    return { requests: page.planRequests.length, heartRate: page.window.readHeartRate() };
  });
  assert.deepEqual(shown, { requests: 0, heartRate: '142' });
});

test('status bez id usuwa pobrany plan', async () => {
  const replies = [RUNNING_IN_STEP_4, withWorkout({ id: undefined })];
  const shown = await openPage(replies, async (page) => {
    await page.reply(1);
    const blocksWithId = page.window.countBlocks();
    await page.reply(2);
    return {
      blocksWithId,
      blocksWithoutId: page.window.countBlocks(),
      heartRate: page.window.readHeartRate(),
    };
  });
  assert.deepEqual(shown, { blocksWithId: 7, blocksWithoutId: 0, heartRate: '142' });
});

test('krok spoza planu ukrywa tylko pasek', async () => {
  const outsidePlan = withWorkout({ step: 8 });
  const replies = [outsidePlan, { ...outsidePlan, hr_bpm: 143 }];
  const shown = await openPage(replies, async (page) => {
    await page.reply(1);
    const requests = page.planRequests.length;
    // The new heart rate shows that the screen is still drawn after the plan came
    await page.reply(2);
    return {
      requests,
      blocks: page.window.countBlocks(),
      heartRate: page.window.readHeartRate(),
      errors: page.errors,
    };
  });
  assert.deepEqual(shown, { requests: 1, blocks: 0, heartRate: '143', errors: [] });
});

test('koniec treningu wypełnia pasek', async () => {
  const finished = withWorkout({ state: 'finished', step: 7, remaining_s: 0, step_remaining_s: 0 });
  const { block, fill } = await openPage([finished], async (page) => {
    await page.reply(1);
    return { block: page.window.readBlockBox(7), fill: page.window.readFillBox(7) };
  });
  // 600 s of 2820 s in the 936 px that the gaps leave
  assertBox(block, { width: 199.1 }, 'block 7');
  assertBox(fill, { width: 199.1 }, 'fill of block 7');
});

function withWorkout(changes) {
  return { ...RUNNING_IN_STEP_4, workout: { ...RUNNING_IN_STEP_4.workout, ...changes } };
}

function openPage(replies, runScenario, options = {}) {
  const helpers = [boxOf, isVisible, shownText, visibleBlocks, findBlock, findFill];
  const beforeLoad = pageSetup(helpers, [installStripReaders, installHeartRateReader]);
  return withTabletPage({ replies, planReplies: [PLAN], beforeLoad, ...options }, runScenario);
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. The parts of the strip have no role or label, so they are found by class.

function installStripReaders() {
  window.countBlocks = () => visibleBlocks().length;

  window.readBlockBoxes = () => visibleBlocks().map(boxOf);

  window.readBlockBox = (number) => boxOf(findBlock(number));

  window.readBlockColors = () => visibleBlocks().map((block) => getComputedStyle(block).backgroundColor);

  window.readFillBox = (number) => boxOf(findFill(number));

  window.readFillColor = (number) => getComputedStyle(findFill(number)).backgroundColor;

  window.readNowBox = () => {
    const now = document.querySelector('.plan-now');
    if (!now) throw new Error('The strip has no .plan-now');
    return boxOf(now);
  };

  window.readMinutesBoxes = () => [...document.querySelectorAll('.plan-minutes')].map(boxOf);

  window.readMinutes = () => [...document.querySelectorAll('.plan-minutes')].map(shownText).join(' ');
}

function installHeartRateReader() {
  window.readHeartRate = () => {
    const heartRate = document.querySelector('[role="group"][aria-label="Tętno"]');
    return heartRate && isVisible(heartRate) ? shownText(heartRate) : '';
  };
}

function visibleBlocks() {
  return [...document.querySelectorAll('.plan-block')].filter(isVisible);
}

// Numbered from 1, like the step of the status
function findBlock(number) {
  const block = visibleBlocks()[number - 1];
  if (!block) throw new Error(`The strip has no .plan-block number ${number}`);
  return block;
}

function findFill(number) {
  const fill = findBlock(number).querySelector('.plan-block-fill');
  if (!fill) throw new Error(`Block ${number} has no .plan-block-fill`);
  return fill;
}

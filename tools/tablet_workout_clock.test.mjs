// Proves that the times of the workout screen in components/web_server/web/tablet go on every second
// between the answers of the device, follow the device when they differ from it, and stand still when the
// workout or the connection ends, in a headless Chrome with a substituted /api/status. The harness
// removes its temporary directory after each page.
// Run: node --test tools/tablet_workout_clock.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import { isVisible, late, pageSetup, shownText, withTabletPage } from './tablet_harness.mjs';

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

// The next request starts 1000 ms after an answer. page.reply() returns about 100 ms after the answer, so
// the waits after it are 100 ms shorter than the time since the answer that a test is about.

test('wolne odpowiedzi nie dają przeskoku', async () => {
  const replies = [
    late(withTimes(45, 1722), 500),
    late(withTimes(44, 1721), 500),
    late(withTimes(42, 1719), 500),
    late(withTimes(41, 1718), 500),
    late(withTimes(39, 1716), 500),
  ];
  const changes = await openPage(replies, (page) => page.window.recordTimes(5300));
  assert.deepEqual(changes.map(({ times }) => times), [
    { step: '0:45', remaining: '28:42', sinceStart: '21:18 / 50:00' },
    { step: '0:44', remaining: '28:41', sinceStart: '21:19 / 50:00' },
    { step: '0:43', remaining: '28:40', sinceStart: '21:20 / 50:00' },
    { step: '0:42', remaining: '28:39', sinceStart: '21:21 / 50:00' },
    { step: '0:41', remaining: '28:38', sinceStart: '21:22 / 50:00' },
    { step: '0:40', remaining: '28:37', sinceStart: '21:23 / 50:00' },
  ]);
  assertGaps(changes, { minMs: 900, maxMs: 1100 });
});

test('jedno nieudane pytanie nie zatrzymuje czasu', async () => {
  const replies = [withTimes(45, 1722), 'offline', withTimes(43, 1720), withTimes(42, 1719)];
  const changes = await openPage(replies, (page) => page.window.recordTimes(3500));
  assert.deepEqual(stepTimes(changes), ['0:45', '0:44', '0:43', '0:42']);
});

test('po utracie połączenia czas stoi, a potem wraca do urządzenia', async () => {
  const replies = [
    withTimes(45, 1722), 'offline', 'offline', 'offline', withTimes(30, 1707), withTimes(29, 1706),
  ];
  const shown = await openPage(replies, async (page) => {
    await page.reply(3);
    const afterSilence = page.window.readTimes().step;
    await page.reply(4);
    const stillSilent = page.window.readTimes().step;
    await page.reply(5);
    const { step, remaining } = page.window.readTimes();
    await page.wait(1100);
    return {
      afterSilence,
      stillSilent,
      afterReturn: { step, remaining },
      secondAfterReturn: page.window.readTimes().step,
    };
  });
  assert.deepEqual(shown, {
    afterSilence: '0:43',
    stillSilent: '0:43',
    afterReturn: { step: '0:30', remaining: '28:27' },
    secondAfterReturn: '0:29',
  });
});

test('spóźniony zegar dogania urządzenie po sekundzie', async () => {
  const slowerAnswer = [late(withTimes(45, 1722), 500), late(withTimes(42, 1719), 570)];
  const afterSlowerAnswer = await openPage(slowerAnswer, (page) => page.window.recordTimes(3500));
  assert.deepEqual(stepTimes(afterSlowerAnswer), ['0:45', '0:44', '0:43', '0:42'], 'slower answer');
  assertGaps(afterSlowerAnswer, { minMs: 800, maxMs: 1100 });

  const failedAnswer = [late(withTimes(45, 1722), 500), 'offline', late(withTimes(42, 1719), 20)];
  const afterFailedAnswer = await openPage(failedAnswer, (page) => page.window.recordTimes(3500));
  assert.deepEqual(stepTimes(afterFailedAnswer), ['0:45', '0:44', '0:43', '0:42'], 'failed answer');
  assertGaps(afterFailedAnswer, { minMs: 800, maxMs: 1100 });

  const slowAnswers = [
    late(withTimes(45, 1722), 500),
    late(withTimes(43, 1720), 500),
    late(withTimes(42, 1719), 500),
    late(withTimes(40, 1717), 500),
  ];
  const duringSlowAnswers = await openPage(slowAnswers, (page) => page.window.recordTimes(5000));
  const expectedTimes = ['0:45', '0:44', '0:43', '0:42', '0:41', '0:40'];
  assert.deepEqual(stepTimes(duringSlowAnswers), expectedTimes, 'slow answers');
  assertGaps(duringSlowAnswers, { minMs: 800, maxMs: 1100 });
});

test('duża różnica jest przyjmowana od razu', async () => {
  const shown = await openPage([withTimes(45, 1722), withTimes(30, 1707)], async (page) => {
    await page.reply(2);
    const { step, remaining } = page.window.readTimes();
    return { step, remaining };
  });
  assert.deepEqual(shown, { step: '0:30', remaining: '28:27' });
});

test('inny trening zaczyna od swoich czasów', async () => {
  const replies = [withWorkout({ id: 'A' }), late(withWorkout({ id: 'B' }), 500)];
  const shown = await openPage(replies, async (page) => {
    await page.reply(1);
    await page.wait(1100);
    const inFirstWorkout = page.window.readTimes().step;
    await page.reply(2);
    const { step, remaining } = page.window.readTimes();
    return { inFirstWorkout, inNextWorkout: { step, remaining } };
  });
  assert.deepEqual(shown, {
    inFirstWorkout: '0:44',
    inNextWorkout: { step: '0:45', remaining: '28:42' },
  });
});

test('przy stojącym pasie czas płynie', async () => {
  const replies = [
    { ...withTimes(45, 1722), belt_stopped: true },
    late({ ...withTimes(42, 1719), belt_stopped: true }, 2000),
  ];
  const step = await openPage(replies, async (page) => {
    await page.reply(1);
    await page.wait(1400);
    return page.window.readTimes().step;
  });
  assert.equal(step, '0:44');
});

test('po końcu treningu czas stoi', async () => {
  for (const state of ['stopped', 'finished']) {
    const ended = withWorkout({ state, step_remaining_s: 44, remaining_s: 1721 });
    const shown = await openPage([withTimes(45, 1722), ended], async (page) => {
      await page.reply(2);
      const atEnd = page.window.readTimes();
      await page.reply(4);
      return { atEnd, later: page.window.readTimes() };
    });
    const expected = { step: '0:44', remaining: '28:41', sinceStart: '21:19 / 50:00' };
    assert.deepEqual(shown, { atEnd: expected, later: expected }, state);
  }
});

test('koniec fazy czeka na urządzenie', async () => {
  const replies = [withTimes(2, 240), late(withTimes(237, 237), 2500)];
  const shown = await openPage(replies, async (page) => {
    await page.reply(1);
    await page.wait(2500);
    const beforeAnswer = page.window.readTimes();
    await page.reply(2);
    const afterAnswer = page.window.readTimes();
    return {
      beforeAnswer: { step: beforeAnswer.step, remaining: beforeAnswer.remaining },
      afterAnswer: { step: afterAnswer.step, remaining: afterAnswer.remaining },
    };
  });
  assert.deepEqual(shown, {
    beforeAnswer: { step: '0:00', remaining: '3:58' },
    afterAnswer: { step: '3:57', remaining: '3:57' },
  });
});

test('czas nie cofa się o sekundę', async () => {
  const changes = await openPage([withTimes(45, 1722)], (page) => page.window.recordTimes(3500));
  assert.deepEqual(stepTimes(changes), ['0:45', '0:44', '0:43']);
});

function withTimes(step_remaining_s, remaining_s) {
  return withWorkout({ step_remaining_s, remaining_s });
}

function withWorkout(changes) {
  return { ...RUNNING, workout: { ...RUNNING.workout, ...changes } };
}

function openPage(replies, runScenario) {
  const helpers = [isVisible, shownText, findNumber, currentTimes];
  const beforeLoad = pageSetup(helpers, [installTimeReaders]);
  return withTabletPage({ replies, beforeLoad }, runScenario);
}

function stepTimes(changes) {
  return changes.map(({ times }) => times.step);
}

function assertGaps(changes, { minMs, maxMs }) {
  changes.slice(1).forEach(({ atMs, times }, index) => {
    const gap = atMs - changes[index].atMs;
    assert.ok(gap >= minMs && gap <= maxMs, `${times.step} came after ${gap} ms, not ${minMs}-${maxMs} ms`);
  });
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other.

function installTimeReaders() {
  const READ_PAUSE_MS = 50;

  window.readTimes = () => {
    const times = currentTimes();
    if (!times) throw new Error('The page does not show the times of a workout');
    return times;
  };

  // Each new set of times with the moment it was first seen, until durationMs after the first answer
  window.recordTimes = async (durationMs) => {
    const changes = [];
    const isOver = () => Date.now() >= window.harness.requests[0]?.endedAt + durationMs;
    while (!isOver()) {
      const times = currentTimes();
      const isChanged = JSON.stringify(times) !== JSON.stringify(changes.at(-1)?.times);
      if (times && isChanged) changes.push({ atMs: Date.now(), times });
      await new Promise((resolve) => setTimeout(resolve, READ_PAUSE_MS));
    }
    return changes;
  };
}

// undefined until the page shows the workout screen
function currentTimes() {
  const step = findNumber('Do końca fazy');
  const remaining = findNumber('Do końca treningu');
  const sinceStart = findNumber('Od startu');
  if (!step || !remaining || !sinceStart) return undefined;

  return { step: shownText(step), remaining: shownText(remaining), sinceStart: shownText(sinceStart) };
}

function findNumber(label) {
  return [...document.querySelectorAll(`[role="group"][aria-label="${label}"]`)].find(isVisible);
}

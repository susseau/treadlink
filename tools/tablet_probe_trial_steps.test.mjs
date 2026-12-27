// Tests how tools/tablet-probe/trial-steps.js judges the points of the treadmill trial from a
// list of recorded events.
// Run: node --test tools/tablet_probe_trial_steps.test.mjs
// Cleanup: none needed, the judgement is a pure function of the events.
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
import test from 'node:test';

const { TRIAL_STEPS } = createRequire(import.meta.url)('./tablet-probe/trial-steps.js');

const BASE_STATUS = {
  treadmill_connected: true,
  has_control: true,
  belt_stopped: false,
  speed_kmh: 0,
  distance_m: 0,
  elapsed_s: 0,
  incline_pct: 0,
  garmin_connected: false,
  version: '0.1.32',
};

const statusEvent = (at, changes = {}) => ({ at, kind: 'status', status: { ...BASE_STATUS, ...changes } });
const judgePoint = (number, events, now) => TRIAL_STEPS[number - 1].evaluate(events, now);

test('point 1 waits for the treadmill', () => {
  const judgement = judgePoint(1, [statusEvent(1000, { treadmill_connected: false })], 1200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Połącz TreadLink z bieżnią z panelu.');
});

test('point 1 waits for control', () => {
  const judgement = judgePoint(1, [statusEvent(1000, { has_control: false })], 1200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Bieżnia połączona, czekam na sterowanie.');
});

test('point 1 passes with control and belt state', () => {
  const judgement = judgePoint(1, [statusEvent(1000)], 1200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, ['Firmware 0.1.32']);
});

test('point 1 fails on firmware without belt state', () => {
  const { belt_stopped: _missing, ...oldStatus } = { ...BASE_STATUS, version: '0.1.23-g1926be3' };

  const judgement = judgePoint(1, [{ at: 1000, kind: 'status', status: oldStatus }], 1200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons,
    ['Firmware 0.1.23-g1926be3 nie podaje stanu pasa: wgraj 0.1.32 albo nowszy.']);
});

test('point 1 without any status is pending', () => {
  const judgement = judgePoint(1, [], 1200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Czekam na odpowiedź TreadLinka.');
});

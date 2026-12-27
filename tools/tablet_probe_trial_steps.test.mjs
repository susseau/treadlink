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
const logEvent = (at, text) => ({ at, kind: 'log', id: at, level: 'I', text });
const logBreak = at => ({ at, kind: 'log_break' });
const tapEvent = (at, name) => ({ at, kind: 'tap', name });
const answerEvent = (at, text) => ({ at, kind: 'answer', text });
const unreachable = at => ({ at, kind: 'unreachable', error: 'TreadLink (tread.local) nie odpowiada' });

const byTime = events => [...events].sort((a, b) => a.at - b.at);
const until = (events, end) => events.filter(event => event.at <= end);
const since = (events, start) => events.filter(event => event.at >= start);
const withoutEntry = (events, text) => events.filter(event => event.text !== text);

function judgePoint(number, events, now) {
  const step = TRIAL_STEPS[number - 1];
  assert.ok(step, `TRIAL_STEPS has no point ${number}`);
  return step.evaluate(events, now);
}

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

const SWITCH_OFF = 'Wyłącz bieżnię wyłącznikiem.';
const WAIT_7_S = 'Poczekaj z włączeniem jeszcze 7 s.';
const LOG_BROKEN = 'Dziennik stracił ciągłość: TreadLink mógł się uruchomić ponownie.';
const SELF_TEST = 'Treadmill in self-test (speed range 0), reconnecting';
const SPEED_RANGE = 'Treadmill max speed 1600';
const CONTROL_GRANTED = 'Treadmill control granted [80 00 01]';
const POWER_ON_TAP = { name: 'power_on', label: 'Włączam' };

const POWER_CYCLE = [
  statusEvent(0),
  statusEvent(5000, { treadmill_connected: false }),
  logEvent(5000, 'Treadmill disconnected'),
  tapEvent(16000, 'power_on'),
  logEvent(20000, 'Treadmill connected'),
  logEvent(21000, SELF_TEST),
  logEvent(24000, 'Treadmill disconnected'),
  logEvent(26000, 'Treadmill connected'),
  logEvent(27000, SPEED_RANGE),
  logEvent(28000, CONTROL_GRANTED),
];
const SWITCHED_OFF = until(POWER_CYCLE, 5000);
const ANSWER = answerEvent(40000, 'nie');

test('asks to switch the treadmill off', () => {
  const judgement = judgePoint(2, until(POWER_CYCLE, 0), 200);

  assert.equal(TRIAL_STEPS[1].title, 'Włączenie bieżni');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, SWITCH_OFF);
});

test('counts down 10 s after the treadmill went off', () => {
  const judgement = judgePoint(2, SWITCHED_OFF, 8000);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, WAIT_7_S);
  assert.equal(judgement.tap, undefined);
});

test('offers the power-on tap after the countdown', () => {
  const judgement = judgePoint(2, SWITCHED_OFF, 15000);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Włącz bieżnię i w tej samej chwili dotknij przycisku.');
  assert.deepEqual(judgement.tap, POWER_ON_TAP);
});

test('a device that goes dark with the treadmill is guided on', () => {
  // Every 0,5 s from 5 s to 19,5 s
  const darkness = Array.from({ length: 30 }, (_, index) => unreachable(5000 + index * 500));
  const events = byTime([
    statusEvent(0),
    ...darkness,
    tapEvent(16000, 'power_on'),
    logBreak(20000),
    ...since(POWER_CYCLE, 20000),
    ANSWER,
  ]);
  const judgeAt = now => judgePoint(2, until(events, now), now);

  assert.equal(judgeAt(6900).instruction, SWITCH_OFF);
  assert.equal(judgeAt(8000).instruction, WAIT_7_S);
  assert.deepEqual(judgeAt(15000).tap, POWER_ON_TAP);
  const judgement = judgeAt(40200);
  assert.equal(judgement.verdict, 'ok');
  assert.equal(judgement.measures[0], 'Od dotknięcia „Włączam” do sterowania: 12,0 s');
});

test('a short network gap is not a switch-off', () => {
  const gap = [5000, 5500, 6000, 6500, 7000, 7500, 8000].map(unreachable);

  const judgement = judgePoint(2, [statusEvent(0), ...gap, statusEvent(8500)], 8700);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, SWITCH_OFF);
});

test('a status read just before the switch-off is not a return', () => {
  const events = [
    statusEvent(0),
    statusEvent(5000),
    logEvent(5100, 'Treadmill disconnected'),
    statusEvent(5600),
    statusEvent(6100, { treadmill_connected: false }),
  ];

  const judgement = judgePoint(2, events, 8000);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Poczekaj z włączeniem jeszcze 8 s.');
});

test('a status that returns too early fails', () => {
  const events = [statusEvent(0), statusEvent(5000, { treadmill_connected: false }), statusEvent(9000)];

  const judgement = judgePoint(2, events, 9200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Bieżnia połączyła się 4,0 s po wyłączeniu, potrzeba 10 s.']);
});

test('a log break without lost connection fails', () => {
  const judgement = judgePoint(2, [statusEvent(0), statusEvent(5000), logBreak(5000)], 5200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, [LOG_BROKEN]);
});

test('a log break after a lost connection counts as switched off', () => {
  const judgement = judgePoint(2, [statusEvent(0), unreachable(5000), logBreak(7000)], 8000);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, WAIT_7_S);
  assert.deepEqual(judgement.warnings, [LOG_BROKEN]);
});

test('switching on too early fails', () => {
  const judgement = judgePoint(2, [...SWITCHED_OFF, logEvent(14900, 'Treadmill connected')], 15100);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Bieżnia połączyła się 9,9 s po wyłączeniu, potrzeba 10 s.']);
});

test('switching on after exactly 10 s is accepted', () => {
  const judgement = judgePoint(2, [...SWITCHED_OFF, logEvent(15000, 'Treadmill connected')], 15200);

  assert.equal(judgement.verdict, 'pending');
});

test('asks about the behaviour once control is back', () => {
  const judgement = judgePoint(2, POWER_CYCLE, 28200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.question, 'Czy bieżnia zachowywała się inaczej niż zwykle?');
});

test('passes with both times and the answer', () => {
  const judgement = judgePoint(2, [...POWER_CYCLE, ANSWER], 40200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, [
    'Od dotknięcia „Włączam” do sterowania: 12,0 s',
    'Od pierwszego połączenia do sterowania: 8,0 s',
    'Obserwacja: nie',
  ]);
});

test('an empty answer in point 2 is noted', () => {
  const judgement = judgePoint(2, [...POWER_CYCLE, answerEvent(40000, '')], 40200);

  assert.equal(judgement.verdict, 'ok');
  assert.equal(judgement.measures.at(-1), 'Obserwacja: bez uwag');
});

test('point 2 excerpt runs from the connection to control', () => {
  const judgement = judgePoint(2, POWER_CYCLE, 28200);

  assert.deepEqual(judgement.excerpt, { since: 'pierwszego połączenia', from: 20000, to: 28000 });
});

test('without the tap reports only the observed time', () => {
  const withoutTap = POWER_CYCLE.filter(event => event.kind !== 'tap');

  const judgement = judgePoint(2, [...withoutTap, ANSWER], 40200);

  assert.deepEqual(judgement.measures.slice(0, 2),
    ['Bez dotknięcia „Włączam”', 'Od pierwszego połączenia do sterowania: 8,0 s']);
});

test('control granted after several attempts counts', () => {
  const events = [
    ...withoutEntry(POWER_CYCLE, CONTROL_GRANTED),
    logEvent(28000, 'Treadmill control granted after 2 attempts [80 00 01]'),
    ANSWER,
  ];

  assert.equal(judgePoint(2, events, 40200).verdict, 'ok');
});

test('point 2 keeps a rejection as a warning', () => {
  const rejection = 'Treadmill rejected [00]: [80 00 05]';

  const judgement = judgePoint(2, byTime([...POWER_CYCLE, logEvent(27500, rejection), ANSWER]), 40200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.warnings, [rejection]);
});

test('fails without the self-test entry', () => {
  const judgement = judgePoint(2, [...withoutEntry(POWER_CYCLE, SELF_TEST), ANSWER], 40200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Brak wpisu: Treadmill in self-test (speed range 0), reconnecting']);
});

test('fails without the speed range entry', () => {
  const judgement = judgePoint(2, [...withoutEntry(POWER_CYCLE, SPEED_RANGE), ANSWER], 40200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Brak wpisu: Treadmill max speed 1600']);
});

test('entries in the wrong order fail', () => {
  const events = byTime([...withoutEntry(POWER_CYCLE, SPEED_RANGE), logEvent(20500, SPEED_RANGE), ANSWER]);

  const judgement = judgePoint(2, events, 40200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Brak wpisu: Treadmill max speed 1600']);
});

test('fails when control does not come back', () => {
  const judgement = judgePoint(2, until(POWER_CYCLE, 21000), 197000);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Brak sterowania 180 s po włączeniu.']);
});

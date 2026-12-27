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
const withoutTaps = events => events.filter(event => event.kind !== 'tap');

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
  const judgement = judgePoint(2, [...withoutTaps(POWER_CYCLE), ANSWER], 40200);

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

const commandEvent = (at, command) => ({ at, kind: 'command', command });

const STOP_BELT = 'Zatrzymaj pas i zamknij podsumowanie na konsoli.';
const START_BELT = 'Uruchom pas z konsoli.';
const SPEED_2_0 = { action: 'set_speed', speed_kmh: 2 };

const BELT_START = [statusEvent(0), statusEvent(10000, { speed_kmh: 1.6 })];
const SPEED_2_0_SENT = [...BELT_START, commandEvent(10000, SPEED_2_0)];
const SPEED_2_0_REACHED = [...SPEED_2_0_SENT, statusEvent(11500, { speed_kmh: 1.9 })];

test('point 3 asks to stop a moving belt first', () => {
  const judgement = judgePoint(3, [statusEvent(0, { speed_kmh: 3 })], 200);

  assert.equal(TRIAL_STEPS[2].title, '2,0 km/h w rozbiegu');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, STOP_BELT);
  assert.equal(judgement.send, undefined);
});

test('point 3 asks for a start on a standing belt', () => {
  const judgement = judgePoint(3, until(BELT_START, 0), 200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, START_BELT);
});

test('a zero right after a reconnect is not a standing belt', () => {
  // Every 0,5 s from 0,5 s to 5 s
  const moving = Array.from({ length: 10 }, (_, index) => statusEvent(500 + index * 500, { speed_kmh: 10 }));

  const judgement = judgePoint(3, [statusEvent(0), ...moving], 5200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.send, undefined);
  assert.equal(judgement.instruction, STOP_BELT);
});

test('stopping the belt on request does not fail point 3', () => {
  const events = [
    statusEvent(0, { speed_kmh: 3 }),
    statusEvent(4000),
    statusEvent(6500),
    statusEvent(10000, { speed_kmh: 1.6 }),
  ];

  const judgement = judgePoint(3, events, 10200);

  assert.equal(judgement.verdict, 'pending');
  assert.deepEqual(judgement.send, { command: SPEED_2_0, dueAt: 10000 });
});

test('point 3 sends 2.0 as soon as the belt moves', () => {
  const judgement = judgePoint(3, BELT_START, 10200);

  assert.equal(judgement.verdict, 'pending');
  assert.deepEqual(judgement.send, { command: { action: 'set_speed', speed_kmh: 2 }, dueAt: 10000 });
});

test('point 3 passes when the belt reaches 2.0', () => {
  const judgement = judgePoint(3, SPEED_2_0_REACHED, 11700);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, ['Prędkość 2,0 km/h po 1,5 s']);
});

test('point 3 keeps a rejection as a warning', () => {
  const rejection = 'Treadmill rejected [02 C8 00]: [80 02 03]';

  const judgement = judgePoint(3, byTime([...SPEED_2_0_REACHED, logEvent(11000, rejection)]), 11700);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.warnings, [rejection]);
});

test('point 3 fails when the treadmill does not take the speed', () => {
  const entry = 'Bieżnia nie przyjęła prędkości 2.0 km/h';

  const judgement = judgePoint(3, [...SPEED_2_0_SENT, logEvent(22000, entry)], 22200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, [entry]);
});

test('point 3 fails after 15 s without the speed', () => {
  const judgement = judgePoint(3, [...SPEED_2_0_SENT, statusEvent(25000, { speed_kmh: 1.6 })], 25100);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Prędkość 2,0 km/h nie weszła w 15 s.']);
});

const SPEED_2_5 = { action: 'set_speed', speed_kmh: 2.5 };
const INCLINE_2 = { action: 'set_incline', incline_pct: 2 };
const KNOWN_INCLINE_ANSWER = 'Treadmill rejected [03 14 00]: [80 03 04 00 00]';
const SPEED_REJECTION = 'Treadmill rejected [02 FA 00]: [80 02 03]';

const SPEED_AND_INCLINE = [
  statusEvent(0, { speed_kmh: 2 }),
  commandEvent(3000, SPEED_2_5),
  statusEvent(4000, { speed_kmh: 2.5 }),
  commandEvent(7000, INCLINE_2),
  statusEvent(8000, { speed_kmh: 2.5, incline_pct: 2 }),
];
const RUNNING = until(SPEED_AND_INCLINE, 0);

function assertPointFails(number, events, reason) {
  const judgement = judgePoint(number, events, events.at(-1).at + 100);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, [reason]);
  assert.equal(judgement.send, undefined);
}

test('point 4 asks for a running belt', () => {
  const judgement = judgePoint(4, [statusEvent(0)], 200);

  assert.equal(TRIAL_STEPS[3].title, '2,5 km/h i nachylenie 2%');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, START_BELT);
});

test('point 4 announces 2.5 three seconds ahead', () => {
  const judgement = judgePoint(4, RUNNING, 200);

  assert.equal(judgement.verdict, 'pending');
  assert.deepEqual(judgement.send, { command: { action: 'set_speed', speed_kmh: 2.5 }, dueAt: 3000 });
});

test('point 4 announces the incline after the speed', () => {
  const judgement = judgePoint(4, until(SPEED_AND_INCLINE, 4000), 4200);

  assert.equal(judgement.verdict, 'pending');
  assert.deepEqual(judgement.send, { command: { action: 'set_incline', incline_pct: 2 }, dueAt: 7000 });
});

test('point 4 passes with both values', () => {
  const judgement = judgePoint(4, SPEED_AND_INCLINE, 8200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, ['Prędkość 2,5 km/h po 1,0 s', 'Nachylenie 2% po 1,0 s']);
});

test('point 4 warns about the known incline answer', () => {
  const judgement = judgePoint(4, [...SPEED_AND_INCLINE, logEvent(8000, KNOWN_INCLINE_ANSWER)], 8200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.warnings, [KNOWN_INCLINE_ANSWER]);
});

test('the known incline answer does not excuse a missing incline', () => {
  const events = [
    ...until(SPEED_AND_INCLINE, 7000),
    logEvent(8000, KNOWN_INCLINE_ANSWER),
    statusEvent(17000, { speed_kmh: 2.5 }),
  ];

  const judgement = judgePoint(4, events, 17100);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Nachylenie 2% nie weszło w 10 s.']);
  assert.deepEqual(judgement.warnings, [KNOWN_INCLINE_ANSWER]);
});

test('point 4 fails on another incline rejection', () => {
  const rejection = 'Treadmill rejected [03 14 00]: [80 03 03]';

  assertPointFails(4, byTime([...SPEED_AND_INCLINE, logEvent(7500, rejection)]), rejection);
});

test('point 4 fails on a speed rejection', () => {
  assertPointFails(4, byTime([...SPEED_AND_INCLINE, logEvent(3500, SPEED_REJECTION)]), SPEED_REJECTION);
});

test('a rejection read after the final status still fails', () => {
  assertPointFails(4, [...SPEED_AND_INCLINE, logEvent(8300, SPEED_REJECTION)], SPEED_REJECTION);
});

test('point 4 fails on a skipped speed', () => {
  const entry = 'Pominięto prędkość 2.5 km/h: czeka komenda bezpieczeństwa';

  assertPointFails(4, [...until(SPEED_AND_INCLINE, 3000), logEvent(3500, entry)], entry);
});

test('a stopped belt ends point 4', () => {
  assertPointFails(4, [...until(SPEED_AND_INCLINE, 4000), statusEvent(5000)], 'Pas stanął w trakcie punktu.');
});

test('emergency stop fails the point', () => {
  for (const number of [1, 2, 4]) {
    assertPointFails(number, [...RUNNING, { at: 1000, kind: 'emergency_stop' }], 'Przerwano przyciskiem STOP.');
  }
});

test('lost treadmill fails the point', () => {
  assertPointFails(4, [...RUNNING, logEvent(1000, 'Treadmill disconnected')], 'Bieżnia się rozłączyła.');
});

test('log break fails the point', () => {
  assertPointFails(4, [...RUNNING, logBreak(1000)], LOG_BROKEN);
});

test('lost connection in the status fails the point', () => {
  assertPointFails(4, [...RUNNING, statusEvent(1000, { treadmill_connected: false })], 'Bieżnia się rozłączyła.');
});

test('refused command fails the point', () => {
  const refusal = { at: 3000, kind: 'command_failed', command: SPEED_2_5, error: 'HTTP 409: no_control' };

  assertPointFails(4, [...RUNNING, refusal], 'Komenda 2,5 km/h nie poszła: HTTP 409: no_control');
});

const RUNNING_2_5 = statusEvent(0, { speed_kmh: 2.5, elapsed_s: 60, distance_m: 100 });
const LAST_COUNTED = { speed_kmh: 2.5, elapsed_s: 72, distance_m: 108 };
const STANDING = { belt_stopped: true, speed_kmh: 0, elapsed_s: 72, distance_m: 110 };
// Every 1 s from 15 s to 25 s
const STANDSTILL = Array.from({ length: 11 }, (_, index) => statusEvent(15000 + index * 1000, STANDING));
const CONSOLE_STOP = [
  RUNNING_2_5,
  tapEvent(10000, 'console_stop'),
  statusEvent(12000, LAST_COUNTED),
  ...STANDSTILL,
];
const EARLY_TAP = tapEvent(8000, 'console_stop');

const changedFrom = (events, start, changes) => events.map(event =>
  event.kind === 'status' && event.at >= start ? statusEvent(event.at, { ...event.status, ...changes }) : event);

test('point 5 asks for the stop', () => {
  const judgement = judgePoint(5, until(CONSOLE_STOP, 0), 200);

  assert.equal(TRIAL_STEPS[4].title, 'Stop z konsoli');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction,
    'Zatrzymaj pas z konsoli i w tej samej chwili dotknij przycisku. Nie zamykaj podsumowania.');
  assert.deepEqual(judgement.tap, { name: 'console_stop', label: 'Stop wciśnięty' });
});

test('point 5 watches the standing belt for 10 s', () => {
  const judgement = judgePoint(5, until(CONSOLE_STOP, 15000), 18000);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Nie zamykaj podsumowania: sprawdzam postój jeszcze 7 s.');
});

test('point 5 passes with both times', () => {
  const judgement = judgePoint(5, CONSOLE_STOP, 25200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, [
    'Od dotknięcia do „pas stoi”: 5,0 s',
    'Od zatrzymania licznika (plus 2 s) do „pas stoi”: 5,0 s',
    'Dystans w postoju: 110 m',
  ]);
});

test('point 5 excerpt starts at the tap', () => {
  const excerpt = { since: 'Stop', from: 10000, to: Infinity };

  assert.deepEqual(judgePoint(5, CONSOLE_STOP, 25200).excerpt, excerpt);
  assert.deepEqual(judgePoint(5, withoutTaps(CONSOLE_STOP), 25200).excerpt, excerpt);
});

test('point 5 accepts the shorter time', () => {
  const judgement = judgePoint(5, byTime([...withoutTaps(CONSOLE_STOP), EARLY_TAP]), 25200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures.slice(0, 2), [
    'Od dotknięcia do „pas stoi”: 7,0 s',
    'Od zatrzymania licznika (plus 2 s) do „pas stoi”: 5,0 s',
  ]);
});

test('point 5 fails when both times exceed 6 s', () => {
  const events = [RUNNING_2_5, EARLY_TAP, statusEvent(10000, LAST_COUNTED), ...STANDSTILL];

  assertPointFails(5, events, '„Pas stoi” po 7,0 s, limit 6 s.');
});

test('point 5 works without the tap', () => {
  const judgement = judgePoint(5, withoutTaps(CONSOLE_STOP), 25200);

  assert.equal(judgement.verdict, 'ok');
  assert.equal(judgement.measures[0], 'Bez dotknięcia „Stop wciśnięty”');
});

test('point 5 fails on a stop state with speed', () => {
  for (const start of [15000, 20000]) {
    assertPointFails(5, changedFrom(CONSOLE_STOP, start, { speed_kmh: 2.5 }),
      'Panel pokazuje „pas stoi” przy prędkości 2,5 km/h.');
  }
});

test('point 5 fails when the distance grows', () => {
  assertPointFails(5, changedFrom(CONSOLE_STOP, 20000, { distance_m: 112 }),
    'Dystans zmienił się w postoju: 110 → 112 m.');
});

test('point 5 fails when the time moves', () => {
  assertPointFails(5, changedFrom(CONSOLE_STOP, 20000, { elapsed_s: 74 }),
    'Czas zmienił się w postoju: 72 → 74 s.');
});

test('point 5 fails when the summary is closed early', () => {
  assertPointFails(5, changedFrom(CONSOLE_STOP, 20000, { belt_stopped: false, elapsed_s: 0 }),
    '„Pas stoi” zniknęło przed końcem sprawdzania.');
});

test('point 5 fails when the panel never shows the stop', () => {
  const stillMoving = statusEvent(20000, { speed_kmh: 2.5, elapsed_s: 80, distance_m: 114 });

  assertPointFails(5, [...until(CONSOLE_STOP, 12000), stillMoving], 'Brak „pas stoi” 10 s po dotknięciu.');
});

test('point 5 fails on zero speed without the stop state', () => {
  const zeroSpeed = statusEvent(13000, { ...LAST_COUNTED, speed_kmh: 0 });

  assertPointFails(5, [...until(CONSOLE_STOP, 12000), zeroSpeed], 'Prędkość spadła do 0 bez „pas stoi”.');
});

const CLOSE_AND_START = 'Zamknij podsumowanie i uruchom pas z konsoli.';

const RESTART = [
  statusEvent(0, { belt_stopped: true }),
  statusEvent(10000),
  statusEvent(20000, { speed_kmh: 1.6 }),
];

test('point 6 asks to close the summary and start', () => {
  const judgement = judgePoint(6, until(RESTART, 0), 200);

  assert.equal(TRIAL_STEPS[5].title, 'Ponowny start');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, CLOSE_AND_START);
});

test('point 6 asks to stop a moving belt first', () => {
  const moving = statusEvent(0, { speed_kmh: 2 });
  const zeroAfterReconnect = [statusEvent(0), statusEvent(500, { speed_kmh: 10 })];

  for (const events of [[moving], zeroAfterReconnect]) {
    const judgement = judgePoint(6, events, 700);
    assert.equal(judgement.verdict, 'pending');
    assert.equal(judgement.instruction, STOP_BELT);
  }
  const stopped = judgePoint(6, [moving, statusEvent(4000)], 4200);
  assert.equal(stopped.verdict, 'pending');
  assert.equal(stopped.instruction, CLOSE_AND_START);
});

test('point 6 waits 3 s after the start', () => {
  assert.equal(judgePoint(6, RESTART, 22000).verdict, 'pending');
});

test('point 6 passes when the belt keeps moving', () => {
  const judgement = judgePoint(6, [...RESTART, statusEvent(23000, { speed_kmh: 1.6 })], 23200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, ['Prędkość po starcie: 1,6 km/h']);
});

test('point 6 fails on a moving belt with the stop state', () => {
  assertPointFails(6, changedFrom(RESTART, 20000, { belt_stopped: true }),
    'Panel pokazuje „pas stoi” przy prędkości 1,6 km/h.');
});

test('point 6 fails when the belt stops again', () => {
  assertPointFails(6, [...RESTART, statusEvent(22000)], 'Pas stanął w ciągu 3 s od startu.');
});

test('point 6 fails when the stop state comes back', () => {
  assertPointFails(6, [...RESTART, statusEvent(22000, { belt_stopped: true })],
    '„Pas stoi” wróciło po ruszeniu pasa.');
});

const STOP = { action: 'stop' };

const PAGE_STOP = [
  statusEvent(0, { speed_kmh: 1.6 }),
  commandEvent(3000, STOP),
  statusEvent(8000, { belt_stopped: true }),
  statusEvent(20000),
  statusEvent(30000, { speed_kmh: 1.6 }),
  commandEvent(30000, SPEED_2_0),
  statusEvent(31000, { speed_kmh: 2 }),
];
const PAGE_STOP_SENT = until(PAGE_STOP, 3000);
const PAGE_RESTARTED = until(PAGE_STOP, 30000);

test('point 7 announces the stop', () => {
  const judgement = judgePoint(7, until(PAGE_STOP, 0), 200);

  assert.equal(TRIAL_STEPS[6].title, 'Stop ze strony');
  assert.equal(judgement.verdict, 'pending');
  assert.deepEqual(judgement.send, { command: { action: 'stop' }, dueAt: 3000 });
});

test('point 7 asks for the next start after the stop', () => {
  const judgement = judgePoint(7, until(PAGE_STOP, 8000), 8200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, CLOSE_AND_START);
});

test('point 7 sends 2.0 after the restart', () => {
  const beforeSpeed = PAGE_RESTARTED.filter(event => event.command !== SPEED_2_0);

  const judgement = judgePoint(7, beforeSpeed, 30200);

  assert.equal(judgement.verdict, 'pending');
  assert.deepEqual(judgement.send, { command: { action: 'set_speed', speed_kmh: 2 }, dueAt: 30000 });
});

test('point 7 passes with both times', () => {
  const judgement = judgePoint(7, PAGE_STOP, 31200);

  assert.equal(judgement.verdict, 'ok');
  assert.deepEqual(judgement.measures, ['Od Stop do „pas stoi”: 5,0 s', 'Prędkość 2,0 km/h po 1,0 s']);
});

test('point 7 excerpt runs from the stop to the result', () => {
  assert.deepEqual(judgePoint(7, PAGE_STOP, 31200).excerpt, { since: 'Stop', from: 3000, to: Infinity });
});

test('point 7 fails when the stop takes too long', () => {
  assertPointFails(7, [...PAGE_STOP_SENT, statusEvent(9500, { belt_stopped: true })],
    '„Pas stoi” po 6,5 s, limit 6 s.');
});

test('point 7 fails when the belt stops before the stop', () => {
  assertPointFails(7, [...until(PAGE_STOP, 0), statusEvent(2000)], 'Pas stanął w trakcie punktu.');
});

test('point 7 fails when the belt stops after the restart', () => {
  assertPointFails(7, [...PAGE_RESTARTED, statusEvent(30500)], 'Pas stanął w trakcie punktu.');
});

test('point 7 fails when the stop is refused', () => {
  const refusal = { at: 3000, kind: 'command_failed', command: STOP, error: 'HTTP 409: no_control' };

  assertPointFails(7, [...until(PAGE_STOP, 0), refusal], 'Komenda Stop nie poszła: HTTP 409: no_control');
});

test('point 7 fails when the stop does not work', () => {
  assertPointFails(7, [...PAGE_STOP_SENT, statusEvent(13000, { speed_kmh: 1.6 })],
    'Brak „pas stoi” 10 s po Stop.');
});

test('point 7 fails when 2.0 comes too late', () => {
  const reason = 'Prędkość 2,0 km/h nie weszła w 15 s.';

  assertPointFails(7, [...PAGE_RESTARTED, statusEvent(45100, { speed_kmh: 2 })], reason);
  assertPointFails(7, [...PAGE_RESTARTED, statusEvent(45000, { speed_kmh: 1.6 })], reason);
});

test('point 7 fails on a skipped speed', () => {
  const entry = 'Pominięto prędkość 2.0 km/h: czeka komenda bezpieczeństwa';

  assertPointFails(7, [...PAGE_RESTARTED, logEvent(30500, entry)], entry);
});

test('point 7 fails on a rejection', () => {
  const rejection = 'Treadmill rejected [08 01]: [80 08 05]';

  assertPointFails(7, [...PAGE_STOP_SENT, logEvent(3500, rejection)], rejection);
});

function assertPointNotes(number, events, now, measures) {
  const judgement = judgePoint(number, events, now);

  assert.equal(judgement.verdict, 'note');
  assert.deepEqual(judgement.measures, measures);
}

const CONSOLE_PAUSE = [
  statusEvent(0, { speed_kmh: 2 }),
  tapEvent(10000, 'pause'),
  statusEvent(15000, { belt_stopped: true }),
];
const PAUSE_TAPPED = until(CONSOLE_PAUSE, 10000);

test('point 8 asks for the pause', () => {
  const judgement = judgePoint(8, until(CONSOLE_PAUSE, 0), 200);

  assert.equal(TRIAL_STEPS[7].title, 'Pauza na konsoli');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Wciśnij pauzę na konsoli i w tej samej chwili dotknij przycisku.');
  assert.deepEqual(judgement.tap, { name: 'pause', label: 'Pauza wciśnięta' });
});

test('point 8 notes the stop state', () => {
  assertPointNotes(8, CONSOLE_PAUSE, 15200,
    ['Po pauzie panel pokazuje „pas stoi”', 'Od dotknięcia do „pas stoi”: 5,0 s']);
});

test('point 8 notes a missing stop state', () => {
  assertPointNotes(8, [...PAUSE_TAPPED, statusEvent(20000, { speed_kmh: 2 })], 20100,
    ['Po pauzie panel nie pokazuje „pas stoi” przez 10 s']);
});

test('point 8 notes zero speed', () => {
  assertPointNotes(8, [...PAUSE_TAPPED, statusEvent(13000)], 13200,
    ['Po pauzie prędkość spadła do 0 bez „pas stoi”']);
});

const STANDING_WITH_WATCH = statusEvent(0, { garmin_connected: true, belt_stopped: true });
const FINISHED = [STANDING_WITH_WATCH, tapEvent(5000, 'finish')];

test('point 9 needs a standing belt', () => {
  const judgement = judgePoint(9, [statusEvent(0, { garmin_connected: true, speed_kmh: 2 })], 200);

  assert.equal(TRIAL_STEPS[8].title, 'Zegarek po Stop');
  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Zatrzymaj pas z konsoli.');
  assert.equal(judgement.tap, undefined);
  assert.equal(judgement.question, undefined);
});

test('point 9 asks for Finish on a standing belt', () => {
  for (const belt_stopped of [true, false]) {
    const judgement = judgePoint(9, [statusEvent(0, { garmin_connected: true, belt_stopped })], 200);

    assert.equal(judgement.verdict, 'pending');
    assert.equal(judgement.instruction,
      'Wybierz Finish na konsoli, nie zamykaj podsumowania i dotknij przycisku.');
    assert.deepEqual(judgement.tap, { name: 'finish', label: 'Finish wybrany' });
    assert.equal(judgement.question, undefined);
  }
});

test('point 9 asks what the watch shows after Finish', () => {
  const judgement = judgePoint(9, FINISHED, 5200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.question, 'Co pokazuje zegarek?');
  assert.equal(judgement.tap, undefined);
});

test('a lost treadmill is not a standing belt', () => {
  const judgement = judgePoint(9, [statusEvent(0, { garmin_connected: true, treadmill_connected: false })], 200);

  assert.equal(judgement.verdict, 'error');
  assert.deepEqual(judgement.reasons, ['Bieżnia się rozłączyła.']);
  assert.equal(judgement.tap, undefined);
});

test('an empty answer in point 9 is noted', () => {
  assertPointNotes(9, [...FINISHED, answerEvent(7000, '')], 7200, ['Zegarek: bez odpowiedzi']);
});

test('point 9 notes the answer', () => {
  assertPointNotes(9, [...FINISHED, answerEvent(7000, '2,0 km/h do zamknięcia podsumowania')], 7200,
    ['Zegarek: 2,0 km/h do zamknięcia podsumowania']);
});

test('point 9 can be skipped without a watch', () => {
  const withoutWatch = statusEvent(0, { garmin_connected: false });

  const judgement = judgePoint(9, [withoutWatch], 200);

  assert.equal(judgement.verdict, 'pending');
  assert.equal(judgement.instruction, 'Zegarek nie jest połączony. Połącz go jako czujnik albo pomiń punkt.');
  assert.deepEqual(judgement.tap, { name: 'no_watch', label: 'Pomiń' });
  assert.equal(judgement.question, undefined);
  assertPointNotes(9, [withoutWatch, tapEvent(5000, 'no_watch')], 5200, ['Pominięto: zegarek niepołączony']);
});

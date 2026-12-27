// Points of the treadmill trial, shared by treadlink-trial.html and its tests. Each point is
// judged anew from the whole list of its events, ordered by time, and keeps no state of its own.
const judge = (verdict, details) =>
  ({ instruction: "", verdict, reasons: [], warnings: [], measures: [], ...details });

const EMERGENCY_STOP = "Przerwano przyciskiem STOP.";

// STOP ends also the points that send nothing
const stoppable = evaluate => (events, now) =>
  events.some(event => event.kind === "emergency_stop")
    ? judge("error", { reasons: [EMERGENCY_STOP] })
    : evaluate(events, now);

function evaluateConnection(events) {
  const latest = events.findLast(event => event.kind === "status");
  if (!latest) return judge("pending", { instruction: "Czekam na odpowiedź TreadLinka." });

  const { version, belt_stopped, treadmill_connected, has_control } = latest.status;
  if (belt_stopped === undefined) {
    return judge("error", { reasons: ["Firmware " + version + " nie podaje stanu pasa: wgraj 0.1.32 albo nowszy."] });
  }
  if (!treadmill_connected) return judge("pending", { instruction: "Połącz TreadLink z bieżnią z panelu." });
  if (!has_control) return judge("pending", { instruction: "Bieżnia połączona, czekam na sterowanie." });
  return judge("ok", { measures: ["Firmware " + version] });
}

const MIN_OFF_MS = 10000;
const CONTROL_LIMIT_MS = 180000;
const SWITCH_OFF_OUTAGE_MS = 2000;
const LOG_BROKEN = "Dziennik stracił ciągłość: TreadLink mógł się uruchomić ponownie.";
// Exact texts from components/ftms_cp/ftms_cp.c, in the order the treadmill causes them
const RESTART_ENTRIES = ["Treadmill in self-test (speed range 0), reconnecting", "Treadmill max speed 1600"];
const CONTROL_GRANTED = /^Treadmill control granted( after \d+ attempts)? \[80 00 01\]$/;

function evaluatePowerOn(events, now) {
  const outages = findOutages(events);
  const warnings = powerOnWarnings(events, outages);
  if (hasBreakOutsideOutages(events, outages)) return judge("error", { reasons: [LOG_BROKEN], warnings });

  const switchOff = findSwitchOff(events, outages, now);
  if (!switchOff) return judge("pending", { instruction: "Wyłącz bieżnię wyłącznikiem.", warnings });

  const powerOn = readPowerOn(events.slice(events.indexOf(switchOff)));
  return { ...judgePowerOn(powerOn, now), warnings };
}

function powerOnWarnings(events, outages) {
  return [
    ...(outages.some(outage => outage.logBreak) ? [LOG_BROKEN] : []),
    ...findRejections(events).map(event => event.text),
  ];
}

const findRejections = events =>
  events.filter(event => event.kind === "log" && event.text.startsWith("Treadmill rejected"));

const hasBreakOutsideOutages = (events, outages) =>
  events.some(event => event.kind === "log_break" && !outages.some(outage => outage.logBreak === event));

// Runs of failed polls. The poll that ends a run gives its status first and its log break second,
// so a break still belongs to the run after one status, but not after two.
function findOutages(events) {
  const outages = [];
  let outage;
  for (const event of events) {
    if (event.kind === "unreachable" && (!outage || outage.end)) {
      outage = { start: event };
      outages.push(outage);
    } else if (event.kind === "log_break" && outage) {
      outage.logBreak = event;
    } else if (event.kind === "status" && outage) {
      if (outage.end) outage = undefined;
      else outage.end = event;
    }
  }
  return outages;
}

const isEntry = (event, text) => event.kind === "log" && event.text === text;
const hasConnection = (event, connected) =>
  event.kind === "status" && event.status.treadmill_connected === connected;

function findSwitchOff(events, outages, now) {
  const startsSwitchOff = event =>
    outages.some(outage => outage.start === event && isSwitchOffOutage(outage, now));
  return events.find(event =>
    hasConnection(event, false) || isEntry(event, "Treadmill disconnected") || startsSwitchOff(event));
}

// TreadLink powered by the treadmill goes dark with it; a return to a connected treadmill without
// a restart was only a network gap
function isSwitchOffOutage({ start, end, logBreak }, now) {
  if (logBreak) return true;
  if (end && hasConnection(end, true)) return false;
  return (end ? end.at : now) - start.at >= SWITCH_OFF_OUTAGE_MS;
}

// Takes the events from the switch-off on
function readPowerOn(events) {
  const [switchOff] = events;
  const countdownEnd = switchOff.at + MIN_OFF_MS;
  const connection = findConnection(events);
  const beforeConnection = connection ? events.slice(0, events.indexOf(connection)) : events;
  const tap = beforeConnection.find(event =>
    event.kind === "tap" && event.name === "power_on" && event.at >= countdownEnd);
  const restart = connection ? readRestart(events.slice(events.indexOf(connection))) : {};
  return { switchOff, countdownEnd, connection, tap, ...restart };
}

// A status alone proves a connection only after a status without one: it may be older than the
// log entry about the switch-off
function findConnection(events) {
  const lossIndex = events.findIndex(event => hasConnection(event, false));
  return events.find((event, index) =>
    isEntry(event, "Treadmill connected")
    || (lossIndex >= 0 && index > lossIndex && hasConnection(event, true)));
}

function readRestart(events) {
  const missingEntries = [];
  let rest = events;
  for (const text of RESTART_ENTRIES) {
    const index = rest.findIndex(event => isEntry(event, text));
    if (index < 0) missingEntries.push(text);
    else rest = rest.slice(index + 1);
  }
  const controlIndex = rest.findIndex(event => event.kind === "log" && CONTROL_GRANTED.test(event.text));
  if (controlIndex < 0) return {};
  const answer = rest.slice(controlIndex).find(event => event.kind === "answer");
  return { missingEntries, control: rest[controlIndex], answer };
}

function judgePowerOn(powerOn, now) {
  const { countdownEnd, connection, tap, control } = powerOn;
  if ((connection ? connection.at : now) < countdownEnd) return judgeShortOffTime(powerOn, now);

  const limitStart = tap ? tap.at : countdownEnd;
  if ((control ? control.at : now) - limitStart >= CONTROL_LIMIT_MS) {
    return judge("error", { reasons: ["Brak sterowania 180 s po włączeniu."] });
  }
  if (control) return judgeObservation(powerOn);
  if (connection || tap) return judge("pending", { instruction: "Poczekaj, aż wróci sterowanie." });
  return judge("pending", {
    instruction: "Włącz bieżnię i w tej samej chwili dotknij przycisku.",
    tap: { name: "power_on", label: "Włączam" },
  });
}

function judgeShortOffTime({ switchOff, countdownEnd, connection }, now) {
  if (connection) {
    const offTime = formatSeconds(connection.at - switchOff.at);
    return judge("error", { reasons: ["Bieżnia połączyła się " + offTime + " po wyłączeniu, potrzeba 10 s."] });
  }
  const secondsLeft = Math.ceil((countdownEnd - now) / 1000);
  return judge("pending", { instruction: "Poczekaj z włączeniem jeszcze " + secondsLeft + " s." });
}

function judgeObservation({ connection, tap, missingEntries, control, answer }) {
  const measures = [
    tap ? "Od dotknięcia „Włączam” do sterowania: " + formatSeconds(control.at - tap.at)
      : "Bez dotknięcia „Włączam”",
    "Od pierwszego połączenia do sterowania: " + formatSeconds(control.at - connection.at),
  ];
  const excerpt = { since: "pierwszego połączenia", from: connection.at, to: control.at };
  if (!answer) {
    return judge("pending", {
      instruction: "Sterowanie wróciło. Odpowiedz na pytanie.",
      question: "Czy bieżnia zachowywała się inaczej niż zwykle?",
      measures,
      excerpt,
    });
  }
  return judge(missingEntries.length ? "error" : "ok", {
    reasons: missingEntries.map(text => "Brak wpisu: " + text),
    measures: [...measures, "Obserwacja: " + (answer.text.trim() || "bez uwag")],
    excerpt,
  });
}

const START_BELT = "Uruchom pas z konsoli.";
const STANDING_MS = 2000;
const COUNTDOWN_MS = 3000;
// The tolerance of components/cmd_queue/cmd_queue.c
const SPEED_TOLERANCE_KMH = 0.15;
const INCLINE_TOLERANCE_PCT = 0.05;
// How a sent command shows in the status and how long that may take
const EFFECTS = {
  set_speed: {
    label: command => "Prędkość " + nameCommand(command),
    reachedAt: speedReached, limitMs: 15000, missed: "nie weszła w 15 s.",
  },
  set_incline: {
    label: command => "Nachylenie " + command.incline_pct + "%",
    reachedAt: inclineReached, limitMs: 10000, missed: "nie weszło w 10 s.",
  },
};

function evaluateStartSpeed(events, now) {
  const warnings = findRejections(events).map(event => event.text);
  const startedAt = beltStart(events, 0);
  const reasons = findFailures(events, startedAt);
  if (reasons.length) return judge("error", { reasons, warnings });

  if (startedAt === Infinity) {
    const latest = events.findLast(event => event.kind === "status");
    const instruction = latest && isMoving(latest) ? "Zatrzymaj pas i zamknij podsumowanie na konsoli." : START_BELT;
    return judge("pending", { instruction, warnings });
  }
  const commands = [{ action: "set_speed", speed_kmh: 2 }];
  return { ...judgeCommands(events, { commands, startedAt, countdownMs: 0 }, now), warnings };
}

function evaluateSpeedAndIncline(events, now) {
  const rejections = findRejections(events);
  const known = rejections.filter(event => isKnownInclineAnswer(event, events));
  const warnings = known.map(event => event.text);
  const startedAt = firstStatusAt(events, isMoving);
  const reasons = findFailures(events, startedAt, rejections.filter(event => !known.includes(event)));
  if (reasons.length) return judge("error", { reasons, warnings });

  if (startedAt === Infinity) return judge("pending", { instruction: START_BELT, warnings });
  const commands = [{ action: "set_speed", speed_kmh: 2.5 }, { action: "set_incline", incline_pct: 2 }];
  return { ...judgeCommands(events, { commands, startedAt, countdownMs: COUNTDOWN_MS }, now), warnings };
}

// The treadmill answers 04 also to an incline it then sets, so the status decides
function isKnownInclineAnswer(rejection, events) {
  const sent = events.find(event => event.kind === "command" && event.command.action === "set_incline");
  return Boolean(sent) && rejection.at >= sent.at
    && /^Treadmill rejected \[03[^\]]*\]: \[80 03 04/.test(rejection.text);
}

// An interruption goes first: without a connection the API gives speed 0, though the belt may move
function findFailures(events, startedAt, rejections = []) {
  const interruptions = interruption(events);
  if (interruptions.length) return interruptions;

  const stopped = events.some(event => event.at > startedAt && event.kind === "status" && !isMoving(event));
  const lostSpeeds = events.filter(event =>
    event.kind === "log" && /^(Pominięto prędkość|Bieżnia nie przyjęła prędkości)/.test(event.text));
  return [
    ...(stopped ? ["Pas stanął w trakcie punktu."] : []),
    ...[...lostSpeeds, ...rejections].map(event => event.text),
  ];
}

function interruption(events) {
  return [...new Set(events.map(describeInterruption).filter(Boolean))];
}

function describeInterruption(event) {
  if (event.kind === "emergency_stop") return EMERGENCY_STOP;
  if (event.kind === "log_break") return LOG_BROKEN;
  if (event.kind === "command_failed") return "Komenda " + nameCommand(event.command) + " nie poszła: " + event.error;
  if (isEntry(event, "Treadmill disconnected") || hasConnection(event, false)) return "Bieżnia się rozłączyła.";
  return "";
}

const isMoving = event => event.kind === "status" && event.status.speed_kmh > 0;

const firstStatusAt = (events, matches) =>
  events.find(event => event.kind === "status" && matches(event))?.at ?? Infinity;

// The time of the first movement after a standstill. Right after a reconnect the API gives speed 0
// before the first measurement, so only a zero that lasts is a standstill.
function beltStart(events, after) {
  let standingSince = Infinity;
  for (const event of events.filter(event => event.kind === "status" && event.at >= after)) {
    const connected = event.status.treadmill_connected;
    if (connected && !isMoving(event)) {
      standingSince = Math.min(standingSince, event.at);
    } else {
      if (connected && event.at - standingSince >= STANDING_MS) return event.at;
      standingSince = Infinity;
    }
  }
  return Infinity;
}

// Each command goes out countdownMs after the belt start or after the effect of the previous one
function judgeCommands(events, { commands, startedAt, countdownMs }, now) {
  const measures = [];
  let readyAt = startedAt;
  for (const command of commands) {
    const { action } = command;
    const sent = events.find(event => event.kind === "command" && event.command.action === action);
    if (!sent) return judge("pending", { measures, send: { command, dueAt: readyAt + countdownMs } });

    const { label, reachedAt, limitMs, missed } = EFFECTS[action];
    readyAt = reachedAt(events, sent);
    if (Math.min(readyAt, now) - sent.at > limitMs) {
      return judge("error", { reasons: [label(command) + " " + missed], measures });
    }
    if (readyAt === Infinity) {
      return judge("pending", { instruction: "Czekam na efekt: " + nameCommand(command), measures });
    }
    measures.push(label(command) + " po " + formatSeconds(readyAt - sent.at));
  }
  return judge("ok", { measures });
}

// Takes the event of the sent command, like inclineReached
function speedReached(events, { at, command }) {
  return firstStatusAt(events, event =>
    event.at > at && Math.abs(event.status.speed_kmh - command.speed_kmh) <= SPEED_TOLERANCE_KMH);
}

function inclineReached(events, { at, command }) {
  return firstStatusAt(events, event =>
    event.at > at && Math.abs(event.status.incline_pct - command.incline_pct) <= INCLINE_TOLERANCE_PCT);
}

function nameCommand({ action, speed_kmh, incline_pct }) {
  if (action === "set_speed") return formatTenths(speed_kmh) + " km/h";
  if (action === "set_incline") return "nachylenie " + incline_pct + "%";
  return "Stop";
}

const formatTenths = value => value.toFixed(1).replace(".", ",");
const formatSeconds = ms => formatTenths(ms / 1000) + " s";

const TRIAL_STEPS = [
  { id: "connection", title: "Firmware i połączenie", evaluate: stoppable(evaluateConnection) },
  { id: "power_on", title: "Włączenie bieżni", evaluate: stoppable(evaluatePowerOn) },
  { id: "start_speed", title: "2,0 km/h w rozbiegu", evaluate: evaluateStartSpeed },
  { id: "speed_and_incline", title: "2,5 km/h i nachylenie 2%", evaluate: evaluateSpeedAndIncline },
];

if (typeof module !== "undefined") module.exports = { TRIAL_STEPS };

// Points of the treadmill trial, shared by treadlink-trial.html and its tests. Each point is
// judged anew from the whole list of its events, ordered by time, and keeps no state of its own.
const judge = (verdict, details) =>
  ({ instruction: "", verdict, reasons: [], warnings: [], measures: [], ...details });

const WAIT_FOR_STATUS = "Czekam na odpowiedź TreadLinka.";
const EMERGENCY_STOP = "Przerwano przyciskiem STOP.";

// STOP ends also the points that send nothing
const stoppable = evaluate => (events, now) =>
  events.some(event => event.kind === "emergency_stop")
    ? judge("error", { reasons: [EMERGENCY_STOP] })
    : evaluate(events, now);

function evaluateConnection(events) {
  const latest = events.findLast(event => event.kind === "status");
  if (!latest) return judge("pending", { instruction: WAIT_FOR_STATUS });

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
const BELT_STOPPED = "Pas stanął w trakcie punktu.";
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

  if (startedAt === Infinity) return { ...askForStart(events, START_BELT), warnings };
  const commands = [{ action: "set_speed", speed_kmh: 2 }];
  return { ...judgeCommands(events, { commands, startedAt, countdownMs: 0 }, now), warnings };
}

// A start counts only from a standstill, so a moving belt has to stop first
function askForStart(events, instruction) {
  const latest = events.findLast(event => event.kind === "status");
  const isBeltMoving = Boolean(latest) && isMoving(latest);
  return judge("pending", {
    instruction: isBeltMoving ? "Zatrzymaj pas i zamknij podsumowanie na konsoli." : instruction,
  });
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

  const lostSpeeds = events.filter(event =>
    event.kind === "log" && /^(Pominięto prędkość|Bieżnia nie przyjęła prędkości)/.test(event.text));
  return [
    ...(standsAfter(events, startedAt) ? [BELT_STOPPED] : []),
    ...[...lostSpeeds, ...rejections].map(event => event.text),
  ];
}

const standsAfter = (events, time) =>
  events.some(event => event.at > time && event.kind === "status" && !isMoving(event));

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

const CLOSE_AND_START = "Zamknij podsumowanie i uruchom pas z konsoli.";
// The treadmill clock runs on after Stop, by about 1 s in
// docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt. The 2 s come from the
// plan of tl-eo6, so without a tap the time to the stop state comes out about 1 s too long.
const CLOCK_RUN_ON_MS = 2000;
const STOP_LIMIT_MS = 6000;
const NO_STOP_MS = 10000;
const STANDSTILL_CHECK_MS = 10000;
const RESTART_CHECK_MS = 3000;

function evaluateConsoleStop(events, now) {
  const reasons = findStopPointFailures(events);
  if (reasons.length) return judge("error", { reasons });
  const movingAt = firstStatusAt(events, isMoving);
  if (movingAt === Infinity) return judge("pending", { instruction: START_BELT });

  const stop = findStop(events, movingAt);
  if (firstStatusAt(events, event => event.at > movingAt && !isMoving(event)) < (stop?.at ?? Infinity)) {
    return judge("error", { reasons: ["Prędkość spadła do 0 bez „pas stoi”."] });
  }
  const tap = events.find(event =>
    event.kind === "tap" && event.name === "console_stop" && event.at <= (stop?.at ?? Infinity));
  return stop ? judgeConsoleStop(events, { stop, tap }, now) : judgeMissingConsoleStop(tap, now);
}

// Any rejection fails the points about the stop state
function findStopPointFailures(events) {
  const failures = findFailures(events, Infinity, findRejections(events));
  if (failures.length) return failures;

  const contradiction = events.find(event => isMoving(event) && event.status.belt_stopped);
  if (!contradiction) return [];
  return ["Panel pokazuje „pas stoi” przy prędkości " + formatTenths(contradiction.status.speed_kmh) + " km/h."];
}

const isStopState = event => event.kind === "status" && event.status.belt_stopped && !isMoving(event);
const findStop = (events, after) => events.find(event => event.at > after && isStopState(event));

function judgeMissingConsoleStop(tap, now) {
  if (!tap) {
    return judge("pending", {
      instruction: "Zatrzymaj pas z konsoli i w tej samej chwili dotknij przycisku. Nie zamykaj podsumowania.",
      tap: { name: "console_stop", label: "Stop wciśnięty" },
    });
  }
  if (now - tap.at > NO_STOP_MS) return judge("error", { reasons: ["Brak „pas stoi” 10 s po dotknięciu."] });
  return judge("pending", { instruction: "Nie zamykaj podsumowania: czekam na „pas stoi”." });
}

function judgeConsoleStop(events, { stop, tap }, now) {
  const clockStopAt = lastClockChangeAt(events, stop) - CLOCK_RUN_ON_MS;
  const sinceTap = tap ? stop.at - tap.at : Infinity;
  const sinceClockStop = stop.at - clockStopAt;
  const measures = [
    tap ? "Od dotknięcia do „pas stoi”: " + formatSeconds(sinceTap) : "Bez dotknięcia „Stop wciśnięty”",
    "Od zatrzymania licznika (plus 2 s) do „pas stoi”: " + formatSeconds(sinceClockStop),
  ];
  const excerpt = stopExcerpt(tap ? tap.at : clockStopAt);

  const lateStop = findLateStop(Math.min(sinceTap, sinceClockStop));
  if (lateStop.length) return judge("error", { reasons: lateStop, measures, excerpt });
  return { ...judgeStandstill(events, { stop, measures }, now), excerpt };
}

function lastClockChangeAt(events, stop) {
  const statuses = events.filter(event => event.kind === "status" && event.at < stop.at);
  return statuses.findLast(({ status }, index) =>
    index === 0 || status.elapsed_s !== statuses[index - 1].status.elapsed_s).at;
}

const stopExcerpt = from => ({ since: "Stop", from, to: Infinity });

const findLateStop = stopMs =>
  stopMs > STOP_LIMIT_MS ? ["„Pas stoi” po " + formatSeconds(stopMs) + ", limit 6 s."] : [];

function judgeStandstill(events, { stop, measures }, now) {
  const { samples, isComplete } = watchBelt(events, stop.at, STANDSTILL_CHECK_MS);
  const reasons = findStandstillFailures(samples, stop.status);
  if (reasons.length) return judge("error", { reasons, measures });

  if (!isComplete) {
    const secondsLeft = Math.max(0, Math.ceil((stop.at + STANDSTILL_CHECK_MS - now) / 1000));
    const instruction = "Nie zamykaj podsumowania: sprawdzam postój jeszcze " + secondsLeft + " s.";
    return judge("pending", { instruction, measures });
  }
  return judge("ok", { measures: [...measures, "Dystans w postoju: " + stop.status.distance_m + " m"] });
}

// Statuses after the given time, up to the first one received at least durationMs later
function watchBelt(events, after, durationMs) {
  const samples = events.filter(event => event.kind === "status" && event.at > after);
  const lastIndex = samples.findIndex(event => event.at - after >= durationMs);
  if (lastIndex < 0) return { samples, isComplete: false };
  return { samples: samples.slice(0, lastIndex + 1), isComplete: true };
}

function findStandstillFailures(samples, { distance_m, elapsed_s }) {
  if (!samples.every(isStopState)) return ["„Pas stoi” zniknęło przed końcem sprawdzania."];

  const moved = samples.find(({ status }) => status.distance_m !== distance_m);
  const ticked = samples.find(({ status }) => status.elapsed_s !== elapsed_s);
  return [
    ...(moved ? ["Dystans zmienił się w postoju: " + distance_m + " → " + moved.status.distance_m + " m."] : []),
    ...(ticked ? ["Czas zmienił się w postoju: " + elapsed_s + " → " + ticked.status.elapsed_s + " s."] : []),
  ];
}

function evaluateRestart(events) {
  const failures = findStopPointFailures(events);
  if (failures.length) return judge("error", { reasons: failures });
  const startedAt = beltStart(events, 0);
  if (startedAt === Infinity) return askForStart(events, CLOSE_AND_START);

  const { samples, isComplete } = watchBelt(events, startedAt, RESTART_CHECK_MS);
  if (samples.some(isStopState)) return judge("error", { reasons: ["„Pas stoi” wróciło po ruszeniu pasa."] });
  if (!samples.every(isMoving)) return judge("error", { reasons: ["Pas stanął w ciągu 3 s od startu."] });
  if (!isComplete) return judge("pending", { instruction: "Sprawdzam, czy pas dalej jedzie." });
  const speed = formatTenths(samples.at(-1).status.speed_kmh);
  return judge("ok", { measures: ["Prędkość po starcie: " + speed + " km/h"] });
}

function evaluatePageStop(events, now) {
  const reasons = findStopPointFailures(events);
  if (reasons.length) return judge("error", { reasons });
  const movingAt = firstStatusAt(events, isMoving);
  if (movingAt === Infinity) return judge("pending", { instruction: START_BELT });

  const command = { action: "stop" };
  const sent = events.find(event => event.kind === "command" && event.command.action === command.action);
  const beforeStop = sent ? events.slice(0, events.indexOf(sent)) : events;
  if (standsAfter(beforeStop, movingAt)) return judge("error", { reasons: [BELT_STOPPED] });
  if (!sent) return judge("pending", { send: { command, dueAt: movingAt + COUNTDOWN_MS } });
  return { ...judgePageStop(events, sent, now), excerpt: stopExcerpt(sent.at) };
}

function judgePageStop(events, sent, now) {
  const stop = findStop(events, sent.at);
  if (!stop) {
    if (now - sent.at > NO_STOP_MS) return judge("error", { reasons: ["Brak „pas stoi” 10 s po Stop."] });
    return judge("pending", { instruction: "Czekam na „pas stoi”." });
  }
  const stopMs = stop.at - sent.at;
  const measures = ["Od Stop do „pas stoi”: " + formatSeconds(stopMs)];
  const lateStop = findLateStop(stopMs);
  if (lateStop.length) return judge("error", { reasons: lateStop, measures });

  const startedAt = beltStart(events, stop.at);
  if (startedAt === Infinity) return { ...askForStart(events, CLOSE_AND_START), measures };
  if (standsAfter(events, startedAt)) return judge("error", { reasons: [BELT_STOPPED], measures });
  const commands = [{ action: "set_speed", speed_kmh: 2 }];
  const speed = judgeCommands(events, { commands, startedAt, countdownMs: 0 }, now);
  return { ...speed, measures: [...measures, ...speed.measures] };
}

// Points that only note what the user and the panel saw, so a rejection does not fail them
const observing = evaluate => (events, now) => {
  const warnings = findRejections(events).map(event => event.text);
  const reasons = interruption(events);
  if (reasons.length) return judge("error", { reasons, warnings });
  return { ...evaluate(events, now), warnings };
};

function evaluateConsolePause(events, now) {
  const movingAt = firstStatusAt(events, isMoving);
  if (movingAt === Infinity) return judge("pending", { instruction: START_BELT });

  const tap = events.find(event => event.kind === "tap" && event.name === "pause");
  const reaction = events.find(event =>
    event.at > movingAt && event.kind === "status" && (event.status.belt_stopped || !isMoving(event)));
  return reaction ? judge("note", { measures: describePauseReaction(reaction, tap) })
    : judgeMissingPauseReaction(tap, now);
}

function judgeMissingPauseReaction(tap, now) {
  if (!tap) {
    return judge("pending", {
      instruction: "Wciśnij pauzę na konsoli i w tej samej chwili dotknij przycisku.",
      tap: { name: "pause", label: "Pauza wciśnięta" },
    });
  }
  if (now - tap.at > NO_STOP_MS) {
    return judge("note", { measures: ["Po pauzie panel nie pokazuje „pas stoi” przez 10 s"] });
  }
  return judge("pending", { instruction: "Czekam na „pas stoi”." });
}

function describePauseReaction(reaction, tap) {
  if (!reaction.status.belt_stopped) return ["Po pauzie prędkość spadła do 0 bez „pas stoi”"];
  return [
    "Po pauzie panel pokazuje „pas stoi”",
    ...(tap && tap.at <= reaction.at ? ["Od dotknięcia do „pas stoi”: " + formatSeconds(reaction.at - tap.at)] : []),
  ];
}

function evaluateWatch(events) {
  const answer = events.find(event => event.kind === "answer");
  if (answer) return judge("note", { measures: ["Zegarek: " + (answer.text.trim() || "bez odpowiedzi")] });
  const isTapped = name => events.some(event => event.kind === "tap" && event.name === name);
  if (isTapped("no_watch")) return judge("note", { measures: ["Pominięto: zegarek niepołączony"] });

  const latest = events.findLast(event => event.kind === "status");
  if (!latest) return judge("pending", { instruction: WAIT_FOR_STATUS });
  if (!latest.status.garmin_connected) {
    return judge("pending", {
      instruction: "Zegarek nie jest połączony. Połącz go jako czujnik albo pomiń punkt.",
      tap: { name: "no_watch", label: "Pomiń" },
    });
  }
  if (isMoving(latest)) return judge("pending", { instruction: "Zatrzymaj pas z konsoli." });
  return isTapped("finish") ? askWhatWatchShows() : askForFinish();
}

const askWhatWatchShows = () =>
  judge("pending", { instruction: "Odpowiedz na pytanie.", question: "Co pokazuje zegarek?" });

const askForFinish = () => judge("pending", {
  instruction: "Wybierz Finish na konsoli, nie zamykaj podsumowania i dotknij przycisku.",
  tap: { name: "finish", label: "Finish wybrany" },
});

const formatTenths = value => value.toFixed(1).replace(".", ",");
const formatSeconds = ms => formatTenths(ms / 1000) + " s";

const TRIAL_STEPS = [
  { id: "connection", title: "Firmware i połączenie", evaluate: stoppable(evaluateConnection) },
  { id: "power_on", title: "Włączenie bieżni", evaluate: stoppable(evaluatePowerOn) },
  { id: "start_speed", title: "2,0 km/h w rozbiegu", evaluate: evaluateStartSpeed },
  { id: "speed_and_incline", title: "2,5 km/h i nachylenie 2%", evaluate: evaluateSpeedAndIncline },
  { id: "console_stop", title: "Stop z konsoli", evaluate: evaluateConsoleStop },
  { id: "restart", title: "Ponowny start", evaluate: evaluateRestart },
  { id: "page_stop", title: "Stop ze strony", evaluate: evaluatePageStop },
  { id: "console_pause", title: "Pauza na konsoli", evaluate: observing(evaluateConsolePause) },
  { id: "watch", title: "Zegarek po Stop", evaluate: observing(evaluateWatch) },
];

if (typeof module !== "undefined") module.exports = { TRIAL_STEPS };

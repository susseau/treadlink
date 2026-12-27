// Text report of the treadmill trial, shared by treadlink-trial.html and its tests. It only
// describes the results it gets and judges nothing.
const RESULT_LABELS = { ok: "ZALICZONY", error: "OBLANY", note: "ZANOTOWANY", pending: "NIEWYKONANY" };
const SINCE_POINT_START = "rozpoczęcia punktu";

function buildTrialReport(trial, results) {
  return [describeTrial(trial, results), ...results.map(describePoint)].join("\n\n");
}

function describeTrial({ startedAt, version }, results) {
  const count = verdict => results.filter(result => result.verdict === verdict).length;
  return [
    "Próba na bieżni (tl-no5), " + startedAt,
    "Firmware: " + version,
    "Zaliczone: " + count("ok") + ", oblane: " + count("error") + ", zanotowane: " + count("note")
      + ", niewykonane: " + count("pending"),
  ].join("\n");
}

function describePoint({ title, verdict, reasons, warnings, measures, logSince, log }) {
  return [
    title + ": " + RESULT_LABELS[verdict],
    ...reasons.map(text => "   Powód: " + text),
    ...warnings.map(text => "   Ostrzeżenie: " + text),
    ...measures.map(text => "   Pomiar: " + text),
    ...describeLog(logSince, log),
  ].join("\n");
}

function describeLog(logSince, log) {
  const heading = "   Dziennik od " + logSince + ":";
  if (log.length) return [heading, ...log.map(describeEntry)];
  return logSince === SINCE_POINT_START ? [] : [heading + " brak wpisów"];
}

// The time looks like formatSeconds() in trial-steps.js, which a script shared with the page
// cannot import
const describeEntry = ({ afterMs, level, text }) =>
  "     +" + (afterMs / 1000).toFixed(1).replace(".", ",") + " s " + level + " " + text;

if (typeof module !== "undefined") module.exports = { buildTrialReport };

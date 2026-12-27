// Points of the treadmill trial, shared by treadlink-trial.html and its tests. Each point is
// judged anew from the whole list of its events, ordered by time, and keeps no state of its own.
const judge = (verdict, details) =>
  ({ instruction: "", verdict, reasons: [], warnings: [], measures: [], ...details });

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

const TRIAL_STEPS = [
  { id: "connection", title: "Firmware i połączenie", evaluate: evaluateConnection },
];

if (typeof module !== "undefined") module.exports = { TRIAL_STEPS };

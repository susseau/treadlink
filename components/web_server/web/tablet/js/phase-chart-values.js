// The places of the phases in the 1024 × 584 px drawing of the workout screen. The neighbours have constant
// places up to its edges, whatever their lengths, because their texts have constant places too.
const PREVIOUS_PHASE_END_X = 104;
const PHASE_START_X = 108;
const PHASE_END_X = 812;
const NEXT_PHASE_START_X = 816;
const DRAWING_END_X = 1024;
// Of the highest and the lowest target of the previous, the current and the next phase, and in a phase
// without a usual speed also of the speed limits
const HIGHEST_VALUE_Y = 172;
const LOWEST_VALUE_Y = 296;
// A heart rate further from the targets is drawn on the edge, and so is a pace further from its scale
const CHART_TOP_Y = 146;
const CHART_BOTTOM_Y = 312;
// The same as BPM_PER_KMH in speed_jump.c of the firmware
const BPM_PER_KMH = 5;
// The ruler of the first entry that is long enough for the phase
const RULERS = [
  { longestPhaseS: 15 * 60, tickS: 30, longTickS: 60 },
  { longestPhaseS: 60 * 60, tickS: 60, longTickS: 300 },
  { longestPhaseS: Infinity, tickS: 300, longTickS: 600 },
];

const NO_CHART = {
  bands: [],
  name: '',
  hrRange: '',
  next: null,
  ruler: { ticks: [], labels: [] },
  average: null,
  mainLines: [],
  thinLines: [],
  dot: null,
};

// What the chart of the current phase draws. bands are the target ranges from the left as { x, y, width,
// height, isActive }. mainLines are the points attributes of the heart rate lines and dot is the present heart
// rate as { x, y }, or null without one; thinLines are of the pace. With isPaceMain the two measures change
// places. next is null in the last phase and average is null without a measured heart rate. Without the plan
// or with the step outside it there is nothing to draw.
function phaseChart({ steps, speedLimits, rows, status, isPaceMain }) {
  const { step } = status.workout;
  const phase = steps[step - 1];
  if (!phase) return NO_CHART;

  const scale = chartScale(steps, status.workout);
  const measurements = shownMeasurements(rows, status, scale);
  const heartRate = heartRateGraph(measurements, scale);
  const pace = paceGraph(measurements, paceScale(phase, scale.yOf, speedLimits), scale);
  const [main, thin] = isPaceMain ? [pace, heartRate] : [heartRate, pace];
  return {
    bands: phaseBands(steps, step, scale),
    name: phaseName(steps, step),
    hrRange: `${phase.hr_low}–${phase.hr_high}`,
    next: nextPhase(steps, step),
    ruler: timeRuler(phase.duration_s, scale),
    average: averageHeartRate(rows, scale),
    mainLines: main.lines,
    thinLines: thin.lines,
    dot: main.dot,
  };
}

// phaseStartS, nowS and the time of xOf are seconds from the start of the workout; yOf takes a heart rate
function chartScale(steps, { step, step_remaining_s }) {
  const phase = steps[step - 1];
  const phaseStartS = steps.slice(0, step - 1).reduce((sum, { duration_s }) => sum + duration_s, 0);
  const pxPerSecond = (PHASE_END_X - PHASE_START_X) / phase.duration_s;
  return {
    phaseStartS,
    nowS: phaseStartS + phase.duration_s - step_remaining_s,
    xOf: (tS) => PHASE_START_X + (tS - phaseStartS) * pxPerSecond,
    yOf: heartRateScale(steps, step),
  };
}

function heartRateScale(steps, step) {
  const shownPhases = steps.slice(Math.max(step - 2, 0), step + 1);
  const highestBpm = Math.max(...shownPhases.map(({ hr_high }) => hr_high));
  const lowestBpm = Math.min(...shownPhases.map(({ hr_low }) => hr_low));
  const heartRateY = linearY(lowestBpm, highestBpm);
  return (bpm) => limitToChart(heartRateY(bpm));
}

function linearY(lowest, highest) {
  const pxPerUnit = (LOWEST_VALUE_Y - HIGHEST_VALUE_Y) / (highest - lowest);
  return (value) => HIGHEST_VALUE_Y + (highest - value) * pxPerUnit;
}

function limitToChart(y) {
  return Math.min(Math.max(y, CHART_TOP_Y), CHART_BOTTOM_Y);
}

// The rows that fit on the drawing up to the present moment, then the present values of the status
function shownMeasurements(rows, status, { nowS, xOf }) {
  return [
    ...rows.filter(({ tS }) => tS <= nowS && xOf(tS) >= 0),
    { tS: nowS, hrBpm: status.hr_bpm, speedKmh: currentSpeedKmh(status) },
  ];
}

function phaseBands(steps, step, { yOf }) {
  return [
    { phase: steps[step - 2], startX: 0, endX: PREVIOUS_PHASE_END_X, isActive: false },
    { phase: steps[step - 1], startX: PHASE_START_X, endX: PHASE_END_X, isActive: true },
    { phase: steps[step], startX: NEXT_PHASE_START_X, endX: DRAWING_END_X, isActive: false },
  ].filter(({ phase }) => phase).map(({ phase, startX, endX, isActive }) => ({
    x: startX,
    y: yOf(phase.hr_high),
    width: endX - startX,
    height: yOf(phase.hr_low) - yOf(phase.hr_high),
    isActive,
  }));
}

// A run has its number among all the runs of the plan, unless it is the only one
function phaseName(steps, step) {
  const { kind } = steps[step - 1];
  const name = PHASE_NAMES[kind] ?? '';
  const runCount = countRuns(steps);
  if (kind !== 'interval' || runCount === 1) return name;

  return `${name} ${countRuns(steps.slice(0, step))}/${runCount}`;
}

function countRuns(steps) {
  return steps.filter(({ kind }) => kind === 'interval').length;
}

function nextPhase(steps, step) {
  const phase = steps[step];
  if (!phase) return null;

  return { hrLow: phase.hr_low, hrHigh: phase.hr_high, duration: formatDuration(phase.duration_s) };
}

// Counts the time left to the end of the phase, so the first tick is on its right edge
function timeRuler(durationS, { phaseStartS, xOf }) {
  const { tickS, longTickS } = RULERS.find(({ longestPhaseS }) => durationS <= longestPhaseS);
  const tickCount = Math.floor(durationS / tickS) + 1;
  const ticks = Array.from({ length: tickCount }, (_, index) => {
    const leftS = index * tickS;
    return { leftS, x: xOf(phaseStartS + durationS - leftS), isLong: leftS % longTickS === 0 };
  });
  return {
    ticks: ticks.map(({ x, isLong }) => ({ x, isLong })),
    labels: ticks
      .filter(({ leftS, isLong }) => isLong && leftS > 0 && leftS < durationS)
      .map(({ x, leftS }) => ({ x, text: formatDuration(leftS) })),
  };
}

// The row of the first second still belongs to the previous phase
function averageHeartRate(rows, { phaseStartS, nowS, yOf }) {
  const heartRates = rows
    .filter(({ tS, hrBpm }) => tS > phaseStartS && tS <= nowS && hrBpm > 0)
    .map(({ hrBpm }) => hrBpm);
  if (heartRates.length === 0) return null;

  const averageBpm = Math.round(heartRates.reduce((sum, bpm) => sum + bpm, 0) / heartRates.length);
  return { y: yOf(averageBpm), text: `ø ${averageBpm}` };
}

function heartRateGraph(measurements, { xOf, yOf }) {
  return graphOf(unbrokenRuns(measurements).map((run) =>
    run.map(({ tS, hrBpm }) => ({ x: xOf(tS), y: yOf(hrBpm) }))));
}

// The measurements between the ones without a heart rate, for which the device sends 0
function unbrokenRuns(measurements) {
  const runs = [[]];
  for (const measurement of measurements) {
    if (measurement.hrBpm > 0) runs[runs.length - 1].push(measurement);
    else runs.push([]);
  }
  return runs;
}

// Drawn from the speed, so a faster pace is higher
function paceGraph(measurements, speedY, { xOf }) {
  return graphOf([measurements.map(({ tS, speedKmh }) => ({ x: xOf(tS), y: speedY(speedKmh) }))]);
}

// The usual speed of the phase is in the middle of its band and the other speeds are at the heart rates
// expected from them, so the band is the usual pace. Without a usual speed the scale comes from the
// speed limits.
function paceScale(phase, yOf, speedLimits) {
  const { hr_low, hr_high, usual_speed_kmh } = phase;
  if (usual_speed_kmh === null) return speedLimitsScale(speedLimits);

  const centerBpm = (hr_low + hr_high) / 2;
  return (speedKmh) => yOf(centerBpm + (speedKmh - usual_speed_kmh) * BPM_PER_KMH);
}

function speedLimitsScale({ minKmh, maxKmh }) {
  if (minKmh === maxKmh) return singleSpeedScale(minKmh);

  const speedY = linearY(minKmh, maxKmh);
  return (speedKmh) => limitToChart(speedY(speedKmh));
}

// linearY would divide by zero for equal limits
function singleSpeedScale(limitKmh) {
  return (speedKmh) => {
    if (speedKmh === limitKmh) return (HIGHEST_VALUE_Y + LOWEST_VALUE_Y) / 2;

    return speedKmh < limitKmh ? CHART_BOTTOM_Y : CHART_TOP_Y;
  };
}

// The last run ends at the present moment, so it is empty when the present measurement is missing
function graphOf(runs) {
  const lastRun = runs[runs.length - 1];
  return {
    lines: runs.filter(isLine).map(pointsText),
    dot: lastRun[lastRun.length - 1] ?? null,
  };
}

// A single point has nothing to join
function isLine(run) {
  return run.length > 1;
}

function pointsText(points) {
  return points.map(({ x, y }) => `${x.toFixed(1)},${y.toFixed(1)}`).join(' ');
}

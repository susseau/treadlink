// The places of the current phase in the 1024 × 584 px drawing of the workout screen
const PHASE_START_X = 108;
const PHASE_END_X = 812;
// Of the highest and the lowest target of the previous, the current and the next phase
const HIGHEST_TARGET_Y = 172;
const LOWEST_TARGET_Y = 296;
// A heart rate outside them is drawn on the edge
const CHART_TOP_Y = 146;
const CHART_BOTTOM_Y = 312;

const NO_CHART = { bands: [], mainLines: [], dot: null };

// What the chart of the current phase draws. bands are the target ranges as { x, y, width, height,
// isActive }, mainLines the points attributes of the heart rate lines and dot the present heart rate as
// { x, y }, or null without one. Without the plan or with the step outside it there is nothing to draw.
function phaseChart({ steps, rows, status }) {
  const phase = steps[status.workout.step - 1];
  if (!phase) return NO_CHART;

  const scale = chartScale(steps, status.workout);
  const samples = shownSamples(rows, status, scale);
  return {
    bands: [activeBand(phase, scale)],
    mainLines: unbrokenRuns(samples).filter(isLine).map((run) => pointsText(run, scale)),
    dot: status.hr_bpm > 0 ? scale.pointOf(samples[samples.length - 1]) : null,
  };
}

// nowS and the time of pointOf are seconds from the start of the workout
function chartScale(steps, { step, step_remaining_s }) {
  const phase = steps[step - 1];
  const phaseStartS = steps.slice(0, step - 1).reduce((sum, { duration_s }) => sum + duration_s, 0);
  const pxPerSecond = (PHASE_END_X - PHASE_START_X) / phase.duration_s;

  const neighbours = steps.slice(Math.max(step - 2, 0), step + 1);
  const highestBpm = Math.max(...neighbours.map(({ hr_high }) => hr_high));
  const lowestBpm = Math.min(...neighbours.map(({ hr_low }) => hr_low));
  const pxPerBeat = (LOWEST_TARGET_Y - HIGHEST_TARGET_Y) / (highestBpm - lowestBpm);

  const xOf = (tS) => PHASE_START_X + (tS - phaseStartS) * pxPerSecond;
  const yOf = (bpm) => HIGHEST_TARGET_Y + (highestBpm - bpm) * pxPerBeat;
  return {
    nowS: phaseStartS + phase.duration_s - step_remaining_s,
    xOf,
    yOf,
    pointOf: ({ tS, hrBpm }) => ({
      x: xOf(tS),
      y: Math.min(Math.max(yOf(hrBpm), CHART_TOP_Y), CHART_BOTTOM_Y),
    }),
  };
}

// The rows that fit on the drawing up to the present moment, then the heart rate of the status
function shownSamples(rows, status, { nowS, xOf }) {
  const samples = rows.filter(({ tS }) => tS <= nowS && xOf(tS) >= 0);
  // The device sends 0 when it has no heart rate
  return status.hr_bpm > 0 ? [...samples, { tS: nowS, hrBpm: status.hr_bpm }] : samples;
}

function activeBand({ hr_low, hr_high }, { yOf }) {
  return {
    x: PHASE_START_X,
    y: yOf(hr_high),
    width: PHASE_END_X - PHASE_START_X,
    height: yOf(hr_low) - yOf(hr_high),
    isActive: true,
  };
}

// The samples between the rows without a heart rate
function unbrokenRuns(samples) {
  const runs = [[]];
  for (const sample of samples) {
    if (sample.hrBpm > 0) runs[runs.length - 1].push(sample);
    else runs.push([]);
  }
  return runs;
}

// A single sample between two breaks has nothing to join
function isLine(run) {
  return run.length > 1;
}

function pointsText(run, { pointOf }) {
  return run.map(pointOf).map(({ x, y }) => `${x.toFixed(1)},${y.toFixed(1)}`).join(' ');
}

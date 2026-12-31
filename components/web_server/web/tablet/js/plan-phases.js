const PHASES_WIDTH_PX = 960;
// The same as the gap of .plan-phases in before-workout.css
const PHASE_GAP_PX = 4;
// A narrower block has no room for the text: the longest name, a range like 115–138, a length like 1:30
const MIN_NAME_WIDTH_PX = 124;
const MIN_HR_RANGE_WIDTH_PX = 90;
const MIN_LENGTH_WIDTH_PX = 48;

const PHASE_NAMES = {
  warmup: 'Rozgrzewka',
  interval: 'Bieg',
  recovery: 'Odpoczynek',
  rest: 'Odpoczynek',
  cooldown: 'Schłodzenie',
};

// The blocks of the plan screen. A text that does not fit in its block is empty.
function planPhases(items) {
  const steps = flatSteps(items);
  const blocksWidthPx = PHASES_WIDTH_PX - PHASE_GAP_PX * (steps.length - 1);
  const pxPerSecond = blocksWidthPx / planDurationS(items);
  return steps.map((step) => planPhase(step, step.duration_s * pxPerSecond));
}

function planPhase({ kind, hr_low, hr_high, duration_s }, widthPx) {
  return {
    name: widthPx >= MIN_NAME_WIDTH_PX ? PHASE_NAMES[kind] ?? '' : '',
    isRun: kind === 'interval',
    hrRange: widthPx >= MIN_HR_RANGE_WIDTH_PX ? `${hr_low}–${hr_high}` : '',
    length: widthPx >= MIN_LENGTH_WIDTH_PX ? formatPhaseLength(duration_s) : '',
    widthPx,
  };
}

function formatPhaseLength(durationS) {
  return durationS % 60 === 0 ? String(durationS / 60) : formatDuration(durationS);
}

// The steps in the order of the run, with each group repeated
function flatSteps(items) {
  return items.flatMap((item) =>
    (isStepGroup(item) ? Array(item.repeat).fill(item.steps).flat() : [item]));
}

function planDurationS(items) {
  return flatSteps(items).reduce((sum, step) => sum + step.duration_s, 0);
}

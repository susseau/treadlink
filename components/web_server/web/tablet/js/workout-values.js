const NO_VALUE = '–';
const MINUS_SIGN = '\u2212';
// Slower than this the pace has no use and would grow without limit
const MIN_PACE_SPEED_KMH = 1;
const STATES_IN_PROGRESS = ['running', 'hr_lost', 'hr_high'];
// The numbers stay in finished and stopped, until the firmware clears the workout to idle
const STATES_WITH_NUMBERS = [...STATES_IN_PROGRESS, 'finished', 'stopped'];

function isWorkoutShown(status) {
  return STATES_WITH_NUMBERS.includes(status.workout?.state);
}

function isWorkoutInProgress(status) {
  return STATES_IN_PROGRESS.includes(status.workout?.state);
}

function pageTitle(status) {
  if (!isWorkoutShown(status)) return 'Trening na dziś';

  // The device sends null for a workout without a name
  return status.workout.name?.trim() || 'Trening';
}

// times come from WorkoutClock, because the times in the status stand still until the next one
function workoutValues(status, times) {
  const { duration_s, distance_m } = status.workout;
  const { remaining_s, step_remaining_s } = times;
  const speedKmh = currentSpeedKmh(status);
  return {
    // The device sends 0 when it has no heart rate
    heartRate: status.hr_bpm > 0 ? String(status.hr_bpm) : NO_VALUE,
    stepRemaining: formatDuration(step_remaining_s),
    sinceStart: formatDuration(duration_s - remaining_s),
    planDuration: formatDuration(duration_s),
    remaining: formatDuration(remaining_s),
    distanceKm: formatDistance(distance_m),
    // Starts again after every 10 km, because the strip has no room for more squares
    fullKilometers: Math.floor(distance_m / 1000) % 10,
    kilometerProgress: (distance_m % 1000) / 1000,
    pace: formatPace(speedKmh),
    incline: formatDecimal(status.incline_pct, 1),
    speed: formatDecimal(speedKmh, 1),
  };
}

// The treadmill keeps sending its last speed after a stop
function currentSpeedKmh({ belt_stopped, speed_kmh }) {
  return belt_stopped ? 0 : speed_kmh;
}

// Cut, not rounded, so the text never shows a kilometer that is not finished yet
function formatDistance(meters) {
  return formatDecimal(Math.floor(meters / 10) / 100, 2);
}

function formatPace(speedKmh) {
  return speedKmh < MIN_PACE_SPEED_KMH ? NO_VALUE : formatDuration(Math.round(3600 / speedKmh));
}

function formatDecimal(number, fractionDigits) {
  return number.toFixed(fractionDigits).replace('.', ',').replace('-', MINUS_SIGN);
}

// Must give the same text as formatElapsed in web/js/telemetry.js. It is a copy, because the old
// panel and the tablet page have separate sets of scripts.
function formatDuration(totalSeconds) {
  const seconds = String(totalSeconds % 60).padStart(2, '0');
  return `${Math.floor(totalSeconds / 60)}:${seconds}`;
}

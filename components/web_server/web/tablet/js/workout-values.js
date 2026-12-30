const NO_VALUE = '–';
// The numbers stay in finished and stopped, until the firmware clears the workout to idle
const STATES_WITH_NUMBERS = ['running', 'hr_lost', 'hr_high', 'finished', 'stopped'];

function isWorkoutShown(status) {
  return STATES_WITH_NUMBERS.includes(status.workout?.state);
}

function workoutValues(status) {
  const { remaining_s, duration_s, step_remaining_s } = status.workout;
  return {
    // The device sends 0 when it has no heart rate
    heartRate: status.hr_bpm > 0 ? String(status.hr_bpm) : NO_VALUE,
    stepRemaining: formatDuration(step_remaining_s),
    sinceStart: formatDuration(duration_s - remaining_s),
    planDuration: formatDuration(duration_s),
    remaining: formatDuration(remaining_s),
  };
}

// Must give the same text as formatElapsed in web/js/telemetry.js. It is a copy, because the old
// panel and the tablet page have separate sets of scripts.
function formatDuration(totalSeconds) {
  const seconds = String(totalSeconds % 60).padStart(2, '0');
  return `${Math.floor(totalSeconds / 60)}:${seconds}`;
}

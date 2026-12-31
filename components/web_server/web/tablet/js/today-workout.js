// Longer than the 15 s after which the service itself answers with an error
const SERVICE_TIMEOUT_MS = 20_000;

async function requestTodayWorkout(serviceUrl) {
  // An address saved through the API can end with slashes
  const url = `${serviceUrl.replace(/\/+$/, '')}/api/workout/today`;
  try {
    return await withTimeout(SERVICE_TIMEOUT_MS, async (signal) => {
      const response = await fetch(url, { signal });
      const workout = await response.json();
      return response.ok && hasWorkoutShape(workout) ? { ok: true, workout } : { ok: false };
    });
  } catch (error) {
    console.warn('Workout not fetched', error);
    return { ok: false };
  }
}

// A copy of hasWorkoutShape in web/js/workout.js, because the old panel and the tablet page have
// separate sets of scripts. It leaves out the jump, which the service never sends.
function hasWorkoutShape(workout) {
  return isFilledList(workout?.steps)
    && workout.steps.every((item) => (isStepGroup(item) ? hasGroupShape(item) : hasStepShape(item)));
}

function isFilledList(list) {
  return Array.isArray(list) && list.length > 0;
}

function isStepGroup(item) {
  return item?.repeat !== undefined;
}

function hasGroupShape(group) {
  return Number.isInteger(group.repeat) && group.repeat >= 1
    && isFilledList(group.steps)
    && group.steps.every((step) => !isStepGroup(step) && hasStepShape(step));
}

function hasStepShape(step) {
  return ['hr_low', 'hr_high', 'duration_s'].every((key) => typeof step?.[key] === 'number');
}

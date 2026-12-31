// Longer than the 15 s after which the service itself answers with an error
const SERVICE_TIMEOUT_MS = 20_000;
// The same as WORKOUT_MAX_STEPS in the firmware
const MAX_STEPS = 64;

const FREE_DAY_ERRORS = ['rest_day', 'no_workout'];
const FREE_DAY = 'W Garminie nie ma planu na dziś.';
const SERVICE_SILENT = 'Usługa treningów nie odpowiada. Sprawdź, czy NAS jest włączony.';
// Differs from the old panel, which blames the connection although the service answered
const UNSUPPORTED_WORKOUT = 'TreadLink nie obsługuje tego treningu';

// The texts in both tables are copies from web/js/garmin.js, because the old panel and the tablet page
// have separate sets of scripts
const SERVICE_ERRORS = {
  login_required: 'Zaloguj się ponownie do Garmina na komputerze',
  garmin_error: 'Garmin nie odpowiada, spróbuj później',
};

// Keys are the "reason" that comes with the error unsupported_workout
const UNSUPPORTED_REASONS = {
  no_hr_range: 'Trening ma krok bez zakresu tętna',
  not_timed: 'Trening ma krok bez czasu trwania',
  too_short: 'Krok albo trening jest za krótki',
  too_long: 'Trening jest dłuższy niż 2 godziny',
  too_many_steps: 'Trening ma ponad 64 kroki',
  no_details: 'Garmin nie podał kroków treningu',
  bad_structure: 'Nieznany układ kroków treningu',
};

// Resolves to { ok: true, workout } or to { ok: false, isFreeDay, message }
async function requestTodayWorkout(serviceUrl) {
  // An address saved through the API can end with slashes
  const url = `${serviceUrl.replace(/\/+$/, '')}/api/workout/today`;
  try {
    return await withTimeout(SERVICE_TIMEOUT_MS, async (signal) => {
      const response = await fetch(url, { signal });
      const body = await response.json();
      return response.ok && hasWorkoutShape(body) ? { ok: true, workout: body } : serviceRefusal(body);
    });
  } catch (error) {
    console.warn('Workout not fetched', error);
    return { ok: false, isFreeDay: false, message: SERVICE_SILENT };
  }
}

function serviceRefusal(body) {
  const isFreeDay = FREE_DAY_ERRORS.includes(body?.error);
  return { ok: false, isFreeDay, message: isFreeDay ? FREE_DAY : describeRefusal(body) };
}

function describeRefusal(body) {
  if (body?.error === 'unsupported_workout') return UNSUPPORTED_REASONS[body.reason] ?? UNSUPPORTED_WORKOUT;
  return SERVICE_ERRORS[body?.error] ?? SERVICE_SILENT;
}

// A copy of hasWorkoutShape in web/js/workout.js, because the old panel and the tablet page have
// separate sets of scripts. It leaves out the jump, which the service never sends.
function hasWorkoutShape(workout) {
  return isFilledList(workout?.steps)
    && workout.steps.every((item) => (isStepGroup(item) ? hasGroupShape(item) : hasStepShape(item)))
    && countSteps(workout.steps) <= MAX_STEPS;
}

// Multiplies instead of expanding the groups, because a damaged repeat can be huge
function countSteps(items) {
  return items.reduce((sum, item) => sum + (isStepGroup(item) ? item.repeat * item.steps.length : 1), 0);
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

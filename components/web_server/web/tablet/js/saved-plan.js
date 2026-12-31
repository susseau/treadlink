const PLAN_STORAGE_KEY = 'treadlink-tablet-plan';

// Returns the saved plan: { workout, date, fetchedAt }. date is the day of the request and not of the
// answer, because a request sent before midnight asked for the workout of the old day.
function savePlan(workout, requestedAt) {
  const savedPlan = { workout, date: localDate(requestedAt), fetchedAt: currentClock() };
  try {
    localStorage.setItem(PLAN_STORAGE_KEY, JSON.stringify(savedPlan));
  } catch (error) {
    // Blocked or full storage only costs the plan after a reload; the page works on without it.
    // An older plan must not come back then in place of this one.
    console.warn('Tablet plan not saved', error);
    forgetPlan();
  }
  return savedPlan;
}

// null without a plan for today
function readTodayPlan() {
  const savedPlan = readSavedPlan();
  return hasSavedPlanShape(savedPlan) && isToday(savedPlan.date) ? savedPlan : null;
}

function forgetPlan() {
  try {
    localStorage.removeItem(PLAN_STORAGE_KEY);
  } catch (error) {
    console.warn('Tablet plan not removed', error);
    emptySavedPlan();
  }
}

function emptySavedPlan() {
  try {
    localStorage.setItem(PLAN_STORAGE_KEY, '');
  } catch (error) {
    // The plan goes away only from the memory of the page, and after a reload it can come back until
    // the end of the day
    console.warn('Tablet plan not emptied', error);
  }
}

function readSavedPlan() {
  try {
    return JSON.parse(localStorage.getItem(PLAN_STORAGE_KEY));
  } catch (error) {
    // Blocked storage or a damaged text; the workout can be fetched again
    console.warn('Tablet plan not read', error);
    return null;
  }
}

function hasSavedPlanShape(savedPlan) {
  return typeof savedPlan?.fetchedAt === 'string' && hasWorkoutShape(savedPlan.workout);
}

function isToday(date) {
  return date === localDate(new Date());
}

// YYYY-MM-DD by the clock of the tablet; toISOString would give the day in UTC
function localDate(time) {
  const month = String(time.getMonth() + 1).padStart(2, '0');
  const day = String(time.getDate()).padStart(2, '0');
  return `${time.getFullYear()}-${month}-${day}`;
}

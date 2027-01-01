const CLOCK_CHECK_MS = 1000;
const NO_STATUS = {};
// Outside the screens, because connecting the treadmill can begin during a workout and last after it
const treadmillFinder = new TreadmillFinder();
const workoutRecord = new WorkoutRecord(renderApp);
const workoutClock = new WorkoutClock(renderApp);

let lastStatus = NO_STATUS;
// Whether the status before the last one still showed the workout screen
let wasWorkoutShown = false;
let connections = {};
let clock = currentClock();

// Before the first drawing, so the page never flashes in the wrong size
keepPageFittedToWindow();
renderApp();
startStatusPolling({ onStatus: showStatus, onSilence: showSilence });
setInterval(updateClock, CLOCK_CHECK_MS);
document.addEventListener('fullscreenchange', renderApp);

function showStatus(status, askedAtMs) {
  wasWorkoutShown = isWorkoutShown(lastStatus);
  lastStatus = status;
  treadmillFinder.followStatus(status);
  workoutRecord.followStatus(status);
  workoutClock.followStatus(status, askedAtMs);
  connections = connectionStates(status);
  renderApp();
}

function showSilence() {
  connections = silentDeviceStates(connections);
  workoutClock.stop();
  renderApp();
}

function updateClock() {
  const time = currentClock();
  if (time === clock) return;

  clock = time;
  renderApp();
}

// Local time of the tablet as HH:MM; toTimeString always starts with HH:MM:SS
function currentClock() {
  return new Date().toTimeString().slice(0, 5);
}

function switchTheme() {
  toggleTheme();
  renderApp();
}

// A rendering bug must not stop the caller, e.g. status polling
function renderApp() {
  try {
    const page = html`
      <${Header}
        title=${pageTitle(lastStatus)}
        connections=${connections}
        fullScreen=${fullScreenState()}
        onToggleFullScreen=${toggleFullScreen}
        theme=${currentTheme()}
        onToggleTheme=${switchTheme}
        clock=${clock}
      />
      ${currentScreen()}`;
    preact.render(page, document.getElementById('app'));
  } catch (error) {
    console.error('Tablet page render failed', error);
  }
}

// Until the first status it is not known whether a workout is running
function currentScreen() {
  if (lastStatus === NO_STATUS) return null;

  if (isWorkoutShown(lastStatus)) {
    return html`<${WorkoutScreen} status=${lastStatus} times=${workoutClock.times} record=${workoutRecord} />`;
  }
  return html`
    <${BeforeWorkout}
      status=${lastStatus}
      treadmillFinder=${treadmillFinder}
      isRightAfterWorkout=${wasWorkoutShown}
    />`;
}

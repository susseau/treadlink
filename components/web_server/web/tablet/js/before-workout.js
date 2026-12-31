// How long the start button waits for the workout to begin after the device accepted it
const START_WAIT_MS = 3000;
// WORKOUT_NAME_SIZE in components/workout/include/workout_plan.h without the byte that ends the text
const DEVICE_NAME_LIMIT_B = 63;

// { workout, fetchedAt } or null. Outside the component, which goes away for the time of a workout,
// while the same plan has to come back after it.
let fetchedPlan = null;

// Chooses the screen for the time without a running workout. A class, because the vendored Preact
// comes without hooks.
class BeforeWorkout extends preact.Component {
  constructor(props) {
    super(props);
    this.state = { isFetching: false, isStarting: false };
    this.fetchPlan = this.fetchPlan.bind(this);
    this.startWorkout = this.startWorkout.bind(this);
  }

  componentDidUpdate(previousProps) {
    const hasSameState = previousProps.status.workout?.state === this.props.status.workout?.state;
    if (!hasSameState && this.state.isStarting) this.unlockStart();
  }

  componentWillUnmount() {
    this.isUnmounted = true;
    clearTimeout(this.unlockTimer);
  }

  render({ status }, { isFetching, isStarting }) {
    if (status.workout?.state === 'armed') {
      return html`<${PlanScreen} plan=${armedPlan(status.workout, fetchedPlan)} />`;
    }
    if (fetchedPlan) {
      return html`
        <${PlanScreen} plan=${shownPlan(fetchedPlan)} isStarting=${isStarting} onStart=${this.startWorkout} />`;
    }
    return html`
      <${MessageScreen}
        title="Gotowy do pobrania"
        detail="Dzisiejszy trening z Garmina"
        Icon=${DownloadIcon}
        action=${isFetching ? 'Pobieranie…' : 'Pobierz trening'}
        isBusy=${isFetching}
        onAction=${this.fetchPlan}
      />`;
  }

  async fetchPlan() {
    this.setState({ isFetching: true });
    const answer = await requestWorkoutFromGarmin();
    if (answer.ok) fetchedPlan = { workout: answer.workout, fetchedAt: currentClock() };
    if (this.isUnmounted) return;

    this.setState({ isFetching: false });
  }

  async startWorkout() {
    this.setState({ isStarting: true });
    const { ok } = await postToDevice('/api/workout/start', workoutForDevice(fetchedPlan.workout));
    // A status with the new state can come before the answer and unlock the button itself
    if (this.isUnmounted || !this.state.isStarting) return;

    if (ok) this.unlockTimer = setTimeout(() => this.unlockStart(), START_WAIT_MS);
    else this.unlockStart();
  }

  unlockStart() {
    clearTimeout(this.unlockTimer);
    this.setState({ isStarting: false });
  }
}

// Reads the address each time, because it can change in the old panel while this page is open
async function requestWorkoutFromGarmin() {
  const config = await readFromDevice('/api/config');
  return config?.garmin_url ? requestTodayWorkout(config.garmin_url) : { ok: false };
}

// The device accepts at most 4096 B, and 64 steps with their kinds are longer
function workoutForDevice(workout) {
  return { ...workout, steps: workout.steps.map(withoutKind) };
}

function withoutKind({ kind, ...item }) {
  return isStepGroup(item) ? { ...item, steps: item.steps.map(withoutKind) } : item;
}

// The workout on the device can come from elsewhere, e.g. from the old panel
function armedPlan(deviceWorkout, plan) {
  if (plan && isSameWorkout(deviceWorkout, plan.workout)) return shownPlan(plan);

  const { name, duration_s } = deviceWorkout;
  return { name: shownName(name), durationS: duration_s, steps: [], fetchedAt: '' };
}

function isSameWorkout(deviceWorkout, workout) {
  // The device sends null for a workout without a name
  return deviceWorkout.duration_s === planDurationS(workout.steps)
    && (deviceWorkout.name ?? '') === nameOnDevice(workout.name);
}

// Must cut a name just like read_name in components/api_json/workout_plan_json.c
function nameOnDevice(name) {
  if (typeof name !== 'string') return '';

  const encoder = new TextEncoder();
  let kept = '';
  let size = 0;
  for (const character of name) {
    size += encoder.encode(character).length;
    if (size > DEVICE_NAME_LIMIT_B) break;
    kept += character;
  }
  return kept;
}

function shownPlan({ workout, fetchedAt }) {
  const { name, steps } = workout;
  return { name: shownName(name), durationS: planDurationS(steps), steps, fetchedAt };
}

function shownName(name) {
  return (typeof name === 'string' && name.trim()) || 'Trening';
}

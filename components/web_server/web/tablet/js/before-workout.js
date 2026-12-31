// How long the tapped button waits for the new state of the workout after the device accepted the command
const NEW_STATE_WAIT_MS = 3000;
const START_PROBLEMS = {
  invalid_workout: 'Trening odrzucony: sprawdź limit tętna',
  no_control: 'Brak sterowania bieżnią',
  workout_active: 'Trening już trwa',
  body_too_large: 'Trening jest za długi dla urządzenia',
  no_connection: 'Brak połączenia z TreadLink',
};
// WORKOUT_NAME_SIZE in components/workout/include/workout_plan.h without the byte that ends the text
const DEVICE_NAME_LIMIT_B = 63;

// { workout, fetchedAt } or null. Outside the component, which goes away for the time of a workout,
// while the same plan has to come back after it.
let fetchedPlan = null;

// Where the plan on the screen comes from
const NO_PLAN = 'none';
const TABLET_PLAN = 'tablet';
const DEVICE_PLAN = 'device';

const INVITATION = {
  title: 'Gotowy do pobrania',
  detail: 'Dzisiejszy trening z Garmina',
  Icon: DownloadIcon,
  action: 'Pobierz trening',
};

// Chooses the screen for the time without a running workout. A class, because the vendored Preact
// comes without hooks.
class BeforeWorkout extends preact.Component {
  constructor(props) {
    super(props);
    // failure is the last answer without a workout, with the time it came, or null.
    // config is the last answer with the settings, or null before it and after a failed reading.
    // command is the start or the cancel that locks its button, or null.
    // problem says why the last command failed, or is empty.
    this.state = { isFetching: false, failure: null, config: null, command: null, problem: '' };
    this.planSource = NO_PLAN;
    this.fetchPlan = this.fetchPlan.bind(this);
    this.startWorkout = this.startWorkout.bind(this);
    this.cancelWorkout = this.cancelWorkout.bind(this);
  }

  componentDidMount() {
    this.readLimitsOfNewPlan();
  }

  componentDidUpdate(previousProps) {
    this.readLimitsOfNewPlan();
    const hasSameState = previousProps.status.workout?.state === this.props.status.workout?.state;
    if (!hasSameState) this.finishCommand('');
  }

  componentWillUnmount() {
    this.isUnmounted = true;
    clearTimeout(this.unlockTimer);
  }

  render({ status }, { command, problem, config }) {
    const limits = limitTexts(config);
    const isSending = command !== null;
    if (status.workout?.state === 'armed') {
      return html`
        <${PlanScreen}
          plan=${armedPlan(status.workout)}
          limits=${limits}
          problem=${problem}
          isWaiting=${true}
          isCancelling=${isSending}
          onCancel=${this.cancelWorkout}
        />`;
    }
    if (fetchedPlan) {
      return html`
        <${PlanScreen}
          plan=${shownPlan(fetchedPlan)}
          limits=${limits}
          problem=${problem}
          isWaiting=${false}
          isStarting=${isSending}
          onStart=${this.startWorkout}
        />`;
    }
    return this.renderMessage();
  }

  renderMessage() {
    const { isFetching, failure } = this.state;
    const { title, detail, Icon, action } = failure ? failureMessage(failure) : INVITATION;
    return html`
      <${MessageScreen}
        title=${title}
        detail=${detail}
        Icon=${Icon}
        action=${isFetching ? 'Pobieranie…' : action}
        isBusy=${isFetching}
        onAction=${this.fetchPlan}
      />`;
  }

  // The limits can change in the old panel, so each time a plan appears they are read again
  readLimitsOfNewPlan() {
    const source = shownPlanSource(this.props.status);
    if (source === this.planSource) return;

    this.planSource = source;
    if (source !== NO_PLAN) this.refreshConfig();
  }

  async refreshConfig() {
    const reading = readFromDevice('/api/config');
    this.newestReading = reading;
    const config = await reading;
    // A reading that hangs can end after a newer one and would bring back old limits
    if (!this.isUnmounted && reading === this.newestReading) this.setState({ config });
    return config;
  }

  async fetchPlan() {
    this.setState({ isFetching: true });
    // Read each time, because the address can change in the old panel while this page is open
    const config = await this.refreshConfig();
    const answer = await requestWorkoutFromGarmin(config);
    const answeredAt = currentClock();
    if (answer.ok) {
      fetchedPlan = { workout: answer.workout, fetchedAt: answeredAt };
      // The limits of this plan came with the address
      this.planSource = TABLET_PLAN;
    }
    if (this.isUnmounted) return;

    this.setState({ isFetching: false, failure: answer.ok ? null : { ...answer, answeredAt } });
  }

  async startWorkout() {
    const workout = workoutForDevice(fetchedPlan.workout);
    const { isRefused, error } = await this.sendCommand('/api/workout/start', workout);
    if (!isRefused) return;

    this.finishCommand(START_PROBLEMS[error] ?? 'Nie udało się rozpocząć treningu');
    // The device refuses a plan above its limits, so they may have changed since they were read
    if (error === 'invalid_workout') this.refreshConfig();
  }

  async cancelWorkout() {
    const { isRefused } = await this.sendCommand('/api/workout/stop');
    if (isRefused) this.finishCommand('Nie udało się anulować');
  }

  // The button stays locked after an accepted command, and the caller finishes a refused one
  async sendCommand(path, body) {
    const command = { path };
    this.setState({ command, problem: '' });
    const { ok, error } = await postToDevice(path, body);
    // A status with the new state can come before the answer and finish the command itself
    if (this.isUnmounted || this.state.command !== command) return { isRefused: false, error: null };

    if (ok) this.unlockTimer = setTimeout(() => this.finishCommand(''), NEW_STATE_WAIT_MS);
    return { isRefused: !ok, error };
  }

  finishCommand(problem) {
    clearTimeout(this.unlockTimer);
    this.setState({ command: null, problem });
  }
}

function shownPlanSource({ workout }) {
  if (workout?.state === 'armed' && !isFetchedPlan(workout)) return DEVICE_PLAN;
  return fetchedPlan ? TABLET_PLAN : NO_PLAN;
}

function limitTexts(config) {
  if (!config) return { hrMaxBpm: NO_VALUE, speedMaxKmh: NO_VALUE };
  return { hrMaxBpm: String(config.hr_max_bpm), speedMaxKmh: formatDecimal(config.speed_max_kmh, 1) };
}

async function requestWorkoutFromGarmin(config) {
  if (!config) return { ok: false, isFreeDay: false, message: 'Brak połączenia z TreadLink.' };
  if (!config.garmin_url) {
    const message = 'Wpisz adres usługi Garmin w ustawieniach starego panelu.';
    return { ok: false, isFreeDay: false, message };
  }
  return requestTodayWorkout(config.garmin_url);
}

function failureMessage({ isFreeDay, message, answeredAt }) {
  if (isFreeDay) {
    return {
      title: 'Dziś bez treningu',
      detail: `${message} Sprawdzono o ${answeredAt}.`,
      Icon: RefreshIcon,
      action: 'Sprawdź ponownie',
    };
  }
  return { title: 'Nie udało się pobrać', detail: message, Icon: RefreshIcon, action: 'Spróbuj ponownie' };
}

// The device accepts at most 4096 B, and 64 steps with their kinds are longer
function workoutForDevice(workout) {
  return { ...workout, steps: workout.steps.map(withoutKind) };
}

function withoutKind({ kind, ...item }) {
  return isStepGroup(item) ? { ...item, steps: item.steps.map(withoutKind) } : item;
}

// The workout on the device can come from elsewhere, e.g. from the old panel
function armedPlan(deviceWorkout) {
  if (isFetchedPlan(deviceWorkout)) return shownPlan(fetchedPlan);

  const { name, duration_s } = deviceWorkout;
  return { name: shownName(name), durationS: duration_s, steps: [], fetchedAt: '' };
}

function isFetchedPlan(deviceWorkout) {
  return fetchedPlan !== null && isSameWorkout(deviceWorkout, fetchedPlan.workout);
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

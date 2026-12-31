// How long the tapped button waits for the new state of the workout after the device accepted the command
const NEW_STATE_WAIT_MS = 3000;
const START_PROBLEMS = {
  invalid_workout: 'Trening odrzucony: sprawdź limit tętna',
  no_control: 'Brak sterowania bieżnią',
  workout_active: 'Trening już trwa',
  body_too_large: 'Trening jest za długi dla urządzenia',
  no_connection: 'Brak połączenia z TreadLink',
};
// How long connecting locks the search. The device waits for the treadmill without end, and a scan ends
// that waiting, so after a failed search the button has to be tapped again.
const CONNECTING_LIMIT_MS = 15_000;
const SEARCH_PROBLEMS = {
  failed: 'Nie udało się połączyć z bieżnią',
  not_found: 'Nie znaleziono bieżni. Sprawdź, czy jest włączona.',
  several: 'Znaleziono kilka bieżni. Wybierz swoją w starym panelu.',
};
// WORKOUT_NAME_SIZE in components/workout/include/workout_plan.h without the byte that ends the text
const DEVICE_NAME_LIMIT_B = 63;

// The last plan as savePlan returns it, or null. Outside the component, which goes away for the time of
// a workout, while the same plan has to come back after it. The storage is read only here, after a reload.
let fetchedPlan = readTodayPlan();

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
    // failure is the last answer without a workout, with the day of its request and the time it came,
    // or null.
    // config is the last answer with the settings, or null before it and after a failed reading.
    // command is the start or the cancel that locks its button, or null.
    // problem says why the last command, the last fetching of a newer plan or the last search for the
    // treadmill failed, or is empty.
    // treadmill is what happens while no treadmill is connected: 'missing', 'searching' or 'connecting'.
    this.state = {
      isFetching: false, failure: null, config: null, command: null, problem: '', treadmill: 'missing',
    };
    this.planSource = NO_PLAN;
    // The search started with the button, until its connecting ends, or null
    this.currentSearch = null;
    this.fetchPlan = this.fetchPlan.bind(this);
    this.startWorkout = this.startWorkout.bind(this);
    this.cancelWorkout = this.cancelWorkout.bind(this);
    this.searchForTreadmill = this.searchForTreadmill.bind(this);
  }

  componentDidMount() {
    this.readLimitsOfNewPlan();
    if (isReconnecting(this.props.status)) this.startConnecting('');
  }

  componentDidUpdate(previousProps) {
    this.readLimitsOfNewPlan();
    const hasSameState = previousProps.status.workout?.state === this.props.status.workout?.state;
    if (!hasSameState) this.finishCommand('');
    this.followTreadmill(previousProps.status);
  }

  componentWillUnmount() {
    this.isUnmounted = true;
    this.currentSearch = null;
    clearTimeout(this.unlockTimer);
    clearTimeout(this.connectingTimer);
  }

  render({ status }) {
    if (status.workout?.state === 'armed') return this.renderArmedPlan();

    const plan = todayPlan();
    return plan ? this.renderTodayPlan(plan) : this.renderMessage();
  }

  renderArmedPlan() {
    const { command, problem, config } = this.state;
    return html`
      <${PlanScreen}
        plan=${armedPlan(this.props.status.workout)}
        limits=${limitTexts(config)}
        problem=${problem}
        isWaiting=${true}
        isCancelling=${command !== null}
        onCancel=${this.cancelWorkout}
      />`;
  }

  renderTodayPlan(plan) {
    const { command, problem, config, isFetching, treadmill } = this.state;
    return html`
      <${PlanScreen}
        plan=${shownPlan(plan)}
        limits=${limitTexts(config)}
        problem=${problem}
        isWaiting=${false}
        isStarting=${command !== null}
        onStart=${this.startWorkout}
        isRefreshing=${isFetching}
        onRefresh=${this.fetchPlan}
        treadmill=${this.props.status.treadmill_connected ? 'connected' : treadmill}
        onSearch=${this.searchForTreadmill}
      />`;
  }

  renderMessage() {
    const { isFetching, failure } = this.state;
    const { title, detail, Icon, action } = isCurrent(failure) ? failureMessage(failure) : INVITATION;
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
    const requestedAt = new Date();
    this.setState({ isFetching: true, problem: '' });
    // Read each time, because the address can change in the old panel while this page is open
    const config = await this.refreshConfig();
    const answer = await requestWorkoutFromGarmin(config);
    updateFetchedPlan(answer, requestedAt);
    // The limits of this plan came with the address
    if (answer.ok) this.planSource = TABLET_PLAN;
    if (this.isUnmounted) return;

    this.setState({ isFetching: false, failure: null });
    if (!answer.ok) this.showFailure(answer, requestedAt);
  }

  showFailure(answer, requestedAt) {
    if (!todayPlan()) {
      const failure = { ...answer, date: localDate(requestedAt), answeredAt: currentClock() };
      this.setState({ failure });
      return;
    }
    this.showProblem(answer.message);
  }

  showProblem(problem) {
    // While the workout waits for the belt, the reason would take the place of the instruction
    if (this.props.status.workout?.state !== 'armed') this.setState({ problem });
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

  followTreadmill(previousStatus) {
    const { status } = this.props;
    if (status.treadmill_connected && !previousStatus.treadmill_connected) {
      this.finishConnecting();
      if (isSearchProblem(this.state.problem)) this.setState({ problem: '' });
      return;
    }
    // A search started with the button ends by its own result or its own limit
    if (this.currentSearch || isReconnecting(status) === isReconnecting(previousStatus)) return;

    if (isReconnecting(status)) this.startConnecting('');
    else this.finishConnecting();
  }

  async searchForTreadmill() {
    const search = {};
    this.currentSearch = search;
    this.setState({ treadmill: 'searching', problem: '' });
    const startConnecting = () => {
      if (this.currentSearch === search) this.startConnecting(SEARCH_PROBLEMS.failed);
    };
    const outcome = await searchTreadmill(startConnecting);
    // The treadmill can connect, or the screen can go away, before the search ends
    if (this.currentSearch !== search) return;

    if (outcome !== 'connecting') {
      this.finishConnecting();
      this.showProblem(SEARCH_PROBLEMS[outcome]);
    } else if (this.state.treadmill === 'searching') {
      // The device refused the scan, because it already has the treadmill
      startConnecting();
    }
  }

  // problemAfterLimit is empty when the device connects by itself
  startConnecting(problemAfterLimit) {
    this.setState({ treadmill: 'connecting' });
    this.connectingTimer = setTimeout(() => {
      this.finishConnecting();
      if (problemAfterLimit) this.showProblem(problemAfterLimit);
    }, CONNECTING_LIMIT_MS);
  }

  finishConnecting() {
    clearTimeout(this.connectingTimer);
    this.currentSearch = null;
    this.setState({ treadmill: 'missing' });
  }
}

// The device tries to connect the saved treadmill by itself
function isReconnecting({ treadmill_connected, reconnecting }) {
  return reconnecting && !treadmill_connected;
}

function isSearchProblem(problem) {
  return Object.values(SEARCH_PROBLEMS).includes(problem);
}

function updateFetchedPlan(answer, requestedAt) {
  if (answer.ok) {
    fetchedPlan = savePlan(answer.workout, requestedAt);
  } else if (answer.isFreeDay) {
    fetchedPlan = null;
    forgetPlan();
  }
  // Other failures keep the plan: a NAS that is silent must not take away a workout already on the tablet
}

function todayPlan() {
  return fetchedPlan && isToday(fetchedPlan.date) ? fetchedPlan : null;
}

// A day without a workout ends at midnight, while the other failures are not about any day
function isCurrent(failure) {
  return failure !== null && (!failure.isFreeDay || isToday(failure.date));
}

function shownPlanSource({ workout }) {
  if (workout?.state === 'armed' && !isFetchedPlan(workout)) return DEVICE_PLAN;
  return todayPlan() ? TABLET_PLAN : NO_PLAN;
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
  const plan = todayPlan();
  return plan !== null && isSameWorkout(deviceWorkout, plan.workout);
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

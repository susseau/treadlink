// The columns of /api/workout/trace that the page reads. The texts are checked before the change to a
// number, because Number('') is 0.
const TRACE_FIELDS = [
  { name: 'tS', column: 't_s', pattern: /^\d+$/ },
  { name: 'hrBpm', column: 'hr_bpm', pattern: /^\d+$/ },
  { name: 'speedKmh', column: 'speed_kmh', pattern: /^\d+(\.\d+)?$/ },
];

const NO_SPEED_LIMITS = { minKmh: 0, maxKmh: 0 };

// Keeps what the device recorded about the shown workout, so that a refreshed page has it too. steps is
// the plan with its groups expanded and rows are the measurements as { tS, hrBpm, speedKmh }, both empty
// until they come. speedLimits come with the plan as { minKmh, maxKmh }, both 0 before it. onChange() is
// called when the plan or the rows come.
class WorkoutRecord {
  constructor(onChange) {
    this.onChange = onChange;
    // The workout from the last status, as { id, steps, speedLimits, rows, isFetchingTrace }, or null
    // without one
    this.workout = null;
    this.isFetchingPlan = false;
  }

  get steps() {
    return this.workout?.steps ?? [];
  }

  get speedLimits() {
    return this.workout?.speedLimits ?? NO_SPEED_LIMITS;
  }

  get rows() {
    return this.workout?.rows ?? [];
  }

  // Each status is also the next try after a failed request
  followStatus(status) {
    const id = status.workout?.id;
    if (!id) {
      this.workout = null;
      return;
    }
    if (this.workout?.id !== id) {
      this.workout = { id, steps: [], speedLimits: NO_SPEED_LIMITS, rows: [], isFetchingTrace: false };
    }
    if (!isWorkoutShown(status)) return;

    if (this.steps.length === 0 && !this.isFetchingPlan) this.fetchPlan();
    if (status.workout.trace_rows > this.rows.length && !this.workout.isFetchingTrace) this.fetchTrace();
  }

  async fetchPlan() {
    const { workout } = this;
    this.isFetchingPlan = true;
    const plan = await readFromDevice('/api/workout/plan');
    this.isFetchingPlan = false;
    // Another workout can start before the answer comes
    if (!plan || this.workout !== workout || plan.id !== workout.id) return;

    if (!areStepsValid(plan.steps) || !areSpeedLimitsValid(plan)) {
      console.warn('Workout plan rejected', plan);
      return;
    }
    workout.steps = plan.steps;
    workout.speedLimits = { minKmh: plan.speed_min_kmh, maxKmh: plan.speed_max_kmh };
    this.onChange();
  }

  async fetchTrace() {
    const { workout } = this;
    workout.isFetchingTrace = true;
    const trace = await readTextFromDevice(`/api/workout/trace?from=${workout.rows.length}`);
    workout.isFetchingTrace = false;
    // Another workout can start before the answer comes
    if (trace === null || this.workout !== workout) return;

    try {
      workout.rows = [...workout.rows, ...traceRows(trace)];
    } catch (error) {
      console.warn('Workout trace rejected', error);
      return;
    }
    this.onChange();
  }
}

function areStepsValid(steps) {
  return Array.isArray(steps) && steps.length > 0 && steps.every(isStepValid);
}

function isStepValid(step) {
  return Number.isInteger(step?.hr_low)
    && Number.isInteger(step.hr_high)
    && Number.isInteger(step.duration_s)
    && step.duration_s > 0
    && step.hr_low < step.hr_high
    && isUsualSpeedValid(step.usual_speed_kmh);
}

// null is a step without a remembered speed
function isUsualSpeedValid(speedKmh) {
  return speedKmh === null || Number.isFinite(speedKmh);
}

// Equal limits are valid: the device sends 2.0 twice for 2.0 and 2.04
function areSpeedLimitsValid({ speed_min_kmh, speed_max_kmh }) {
  return Number.isFinite(speed_min_kmh)
    && Number.isFinite(speed_max_kmh)
    && speed_min_kmh <= speed_max_kmh;
}

// The rows of the CSV under its header. Throws when a read column is missing or a row has another text
// in it than a number, so that a damaged answer adds no rows and their number stays the index of the
// next row on the device.
function traceRows(csv) {
  const [header, ...lines] = csv.trimEnd().split('\n');
  const columns = header.split(',');
  const fields = TRACE_FIELDS.map((field) => ({ ...field, index: columns.indexOf(field.column) }));
  const missing = fields.find(({ index }) => index < 0);
  if (missing) throw new Error(`The trace has no column ${missing.column}`);

  return lines.map((line) => traceRow(line.split(','), fields));
}

function traceRow(cells, fields) {
  return Object.fromEntries(fields.map(({ name, column, pattern, index }) => {
    const text = cells[index] ?? '';
    if (!pattern.test(text)) throw new Error(`The trace has "${text}" in the column ${column}`);

    return [name, Number(text)];
  }));
}

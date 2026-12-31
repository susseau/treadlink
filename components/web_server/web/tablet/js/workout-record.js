// Keeps what the device recorded about the shown workout, so that a refreshed page has it too. steps is
// the plan with its groups expanded, empty until it comes. onChange() is called when it comes.
class WorkoutRecord {
  constructor(onChange) {
    this.onChange = onChange;
    // The workout from the last status, as { id, steps }, or null without one
    this.workout = null;
    this.isFetchingPlan = false;
  }

  get steps() {
    return this.workout?.steps ?? [];
  }

  // Each status is also the next try after a failed request
  followStatus(status) {
    const id = status.workout?.id;
    if (!id) {
      this.workout = null;
      return;
    }
    if (this.workout?.id !== id) this.workout = { id, steps: [] };
    if (isWorkoutShown(status) && this.steps.length === 0 && !this.isFetchingPlan) this.fetchPlan();
  }

  async fetchPlan() {
    const { workout } = this;
    this.isFetchingPlan = true;
    const plan = await readFromDevice('/api/workout/plan');
    this.isFetchingPlan = false;
    // Another workout can start before the answer comes
    if (!plan || this.workout !== workout || plan.id !== workout.id) return;

    if (!areStepsValid(plan.steps)) {
      console.warn('Workout plan rejected', plan);
      return;
    }
    workout.steps = plan.steps;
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
    && step.hr_low < step.hr_high;
}

// A late clock shortens its seconds to this until it catches up with the device
const MIN_SECOND_MS = 900;
// The first status can put the end too late by a part of a second and the time of the answer, which is
// at most REQUEST_TIMEOUT_MS. The clock makes up for that much second by second and jumps over more.
const MAX_CATCH_UP_S = 4;

// Counts the seconds of a workout in progress between the statuses, which come less often than every
// second. Each status corrects it, so it never goes far from the device. onSecond() is called when a new
// second comes. The time comes from performance.now(), because the clock of the tablet can be changed
// during a workout.
class WorkoutClock {
  constructor(onSecond) {
    this.onSecond = onSecond;
    // The workout from the last status; these are its times until one comes
    this.workout = { remaining_s: 0, step_remaining_s: 0 };
    // The shown seconds until the end of the workout and the moment they last changed
    this.remaining_s = 0;
    this.changedAtMs = 0;
    // When the workout ends, or null while the clock stands still
    this.endMs = null;
    this.nextTick = undefined;
  }

  // Both times come from one count, so they change together
  get times() {
    const sinceStatus_s = this.workout.remaining_s - this.remaining_s;
    return {
      remaining_s: this.remaining_s,
      step_remaining_s: Math.max(this.workout.step_remaining_s - sinceStatus_s, 0),
    };
  }

  // askedAtMs is the performance.now() from just before the request for this status
  followStatus(status, askedAtMs) {
    if (!status.workout) {
      this.stop();
      return;
    }
    const isSameWorkout = status.workout.id === this.workout.id;
    this.workout = status.workout;
    if (isWorkoutInProgress(status)) {
      this.followRunning(askedAtMs, isSameWorkout);
    } else {
      this.stop();
      this.remaining_s = this.workout.remaining_s;
    }
  }

  followRunning(askedAtMs, isSameWorkout) {
    const now = performance.now();
    if (this.endMs === null || !isSameWorkout) {
      this.start(now);
    } else {
      this.correctEnd(askedAtMs, now);
      this.updateRemaining(now);
    }
    this.planTick(now);
  }

  // Leaves the shown times as they are; the next status starts the clock again
  stop() {
    clearTimeout(this.nextTick);
    this.endMs = null;
  }

  start(now) {
    this.remaining_s = this.workout.remaining_s;
    this.changedAtMs = now;
    this.endMs = now + this.remaining_s * 1000;
  }

  // The device sends full seconds and read them between the request and the answer, so the real end is
  // within these limits
  correctEnd(askedAtMs, now) {
    const { remaining_s } = this.workout;
    const earliestEndMs = askedAtMs + (remaining_s - 1) * 1000;
    const latestEndMs = now + remaining_s * 1000;
    this.endMs = Math.min(Math.max(this.endMs, earliestEndMs), latestEndMs);
  }

  updateRemaining(now) {
    const counted_s = Math.max(Math.ceil((this.endMs - now) / 1000), 0);
    const late_s = this.remaining_s - counted_s;
    // The time does not go back by one second, it waits for the device
    if (late_s === 0 || late_s === -1) return;

    const isCatchingUp = late_s > 0 && late_s <= MAX_CATCH_UP_S;
    if (isCatchingUp && now < this.changedAtMs + MIN_SECOND_MS) return;

    this.remaining_s = isCatchingUp ? this.remaining_s - 1 : counted_s;
    this.changedAtMs = now;
  }

  planTick(now) {
    clearTimeout(this.nextTick);
    if (this.remaining_s === 0) return;

    const secondEndMs = this.endMs - (this.remaining_s - 1) * 1000;
    const tickAtMs = Math.max(secondEndMs, this.changedAtMs + MIN_SECOND_MS);
    // A timer can fire a fraction of a millisecond too early, and then the next one must not wait 0 ms
    this.nextTick = setTimeout(() => this.tick(), Math.max(tickAtMs - now, 1));
  }

  tick() {
    const now = performance.now();
    this.updateRemaining(now);
    this.planTick(now);
    this.onSecond();
  }
}

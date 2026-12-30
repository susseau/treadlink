function WorkoutScreen({ status }) {
  const { heartRate, stepRemaining, sinceStart, planDuration, remaining } = workoutValues(status);
  return html`
    <main class="workout">
      <div class="workout-strip">
        <${StripNumber} label="Od startu" Icon=${TimerIcon} value=${`${sinceStart} / ${planDuration}`} />
        <${StripNumber} label="Do końca treningu" Icon=${FlagIcon} value=${remaining} />
      </div>
      <${HeartRate} value=${heartRate} />
      <div class="big-number step-remaining" role="group" aria-label="Do końca fazy">
        ${stepRemaining}
      </div>
    </main>`;
}

function StripNumber({ label, Icon, value }) {
  return html`
    <div class="strip-number" role="group" aria-label=${label}>
      <${Icon} />
      <span class="strip-value">${value}</span>
    </div>`;
}

function HeartRate({ value }) {
  const isMissing = value === NO_VALUE;
  return html`
    <div
      class=${isMissing ? 'big-number heart-rate heart-rate-missing' : 'big-number heart-rate'}
      role="group"
      aria-label="Tętno"
    >
      ${value}
    </div>`;
}

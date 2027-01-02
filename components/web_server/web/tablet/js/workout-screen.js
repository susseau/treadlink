// A touch of the big numbers swaps the heart rate and the pace, also in the chart. A class, because the
// vendored Preact comes without hooks.
class WorkoutScreen extends preact.Component {
  constructor(props) {
    super(props);
    this.state = { isPaceMain: false };
    this.swapMeasures = this.swapMeasures.bind(this);
  }

  render({ status, times, record }, { isPaceMain }) {
    const values = workoutValues(status, times);
    const heartRate = { label: 'Tętno', Icon: HeartIcon, value: values.heartRate, unit: 'bpm' };
    const pace = { label: 'Tempo', Icon: FootprintsIcon, value: values.pace, unit: 'min/km' };
    const [mainMeasure, stripMeasure] = isPaceMain ? [pace, heartRate] : [heartRate, pace];
    return html`
      <main class="workout">
        <${PhaseChart}
          steps=${record.steps}
          speedLimits=${record.speedLimits}
          rows=${record.rows}
          status=${status}
          isPaceMain=${isPaceMain}
        />
        <${PlanStrip} steps=${record.steps} workout=${status.workout} />
        <${WorkoutStrip} values=${values} lastMeasure=${stripMeasure} />
        <${MainNumber} label=${mainMeasure.label} value=${mainMeasure.value} />
        <${StepRemaining} value=${values.stepRemaining} />
        <${CornerNumber} side="left" label="Nachylenie" Icon=${TrendingUpIcon} value=${values.incline} unit="%" />
        <${CornerNumber} side="right" label="Prędkość" Icon=${GaugeIcon} value=${values.speed} unit="km/h" />
        ${isWorkoutInProgress(status) && html`<${EndButton} />`}
        <${SwapButton} onTap=${this.swapMeasures} />
      </main>`;
  }

  swapMeasures() {
    this.setState(({ isPaceMain }) => ({ isPaceMain: !isPaceMain }));
  }
}

// lastMeasure is the pace, or the heart rate after the swap
function WorkoutStrip({ values, lastMeasure }) {
  return html`
    <div class="workout-strip">
      <${StripNumber} label="Od startu" Icon=${TimerIcon} value=${`${values.sinceStart} / ${values.planDuration}`} />
      <${StripNumber} label="Do końca treningu" Icon=${FlagIcon} value=${values.remaining} />
      <${StripNumber} label="Dystans" Icon=${RouteIcon} value=${values.distanceKm} unit="km">
        <${KilometerMarker} full=${values.fullKilometers} progress=${values.kilometerProgress} />
      <//>
      <${StripNumber} ...${lastMeasure} />
    </div>`;
}

function StripNumber({ label, Icon, value, unit, children }) {
  return html`
    <div class="strip-number" role="group" aria-label=${label}>
      <${Icon} />
      <span class="strip-value">${value}</span>
      ${unit && value !== NO_VALUE && html`<span class="unit">${unit}</span>`}
      ${children}
    </div>`;
}

// One square for each full kilometer, then a frame that fills up during the current one
function KilometerMarker({ full, progress }) {
  const squares = Array.from({ length: full }, () => html`<span class="kilometer-square"></span>`);
  // Nine squares of the full size would not fit in the strip
  const squaresClass = full < 5 ? 'kilometer-squares' : 'kilometer-squares kilometer-squares-narrow';
  return html`
    <div class="kilometer-marker">
      ${full > 0 && html`<div class=${squaresClass}>${squares}</div>`}
      <div class="kilometer-progress">
        <div class="kilometer-progress-fill" style=${{ width: `${progress * 100}%` }}></div>
      </div>
    </div>`;
}

// The heart rate, or the pace after the swap
function MainNumber({ label, value }) {
  const isMissing = value === NO_VALUE;
  return html`
    <div
      class=${isMissing ? 'big-number main-number main-number-missing' : 'big-number main-number'}
      role="group"
      aria-label=${label}
    >
      ${value}
    </div>`;
}

function StepRemaining({ value }) {
  // From 100 minutes on
  const isLong = value.length > '99:59'.length;
  return html`
    <div
      class=${isLong ? 'big-number step-remaining step-remaining-long' : 'big-number step-remaining'}
      role="group"
      aria-label="Do końca fazy"
    >
      ${value}
    </div>`;
}

// The value comes first for screen readers; the styles put it under its icon and unit
function CornerNumber({ side, label, Icon, value, unit }) {
  return html`
    <div class=${`corner-number corner-number-${side}`} role="group" aria-label=${label}>
      <span class="corner-value">${value}</span>
      <div class="corner-heading">
        <${Icon} />
        <span class="unit">${unit}</span>
      </div>
    </div>`;
}

// Lies over the big numbers and leaves them out, so that screen readers still read them as groups
function SwapButton({ onTap }) {
  return html`
    <button type="button" class="swap-button" aria-label="Zamień tętno i tempo" onClick=${onTap}>
      <${SwapIcon} />
    </button>`;
}

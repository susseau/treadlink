const SEARCH_LABELS = {
  missing: 'Szukaj bieżni',
  searching: 'Szukanie…',
  connecting: 'Łączenie…',
};

// plan.fetchedAt is empty for a workout that did not come from this tablet. isWaiting means that the
// workout is started and waits for the belt. limits are ready texts, and so is problem, empty without one.
// isRefreshing means that a newer plan is being fetched. treadmill is 'connected', 'missing', 'searching'
// or 'connecting', and matters only before the start. isStartLocked blocks only the start.
function PlanScreen(props) {
  const { plan, limits, problem, isWaiting, isStarting, isRefreshing, treadmill } = props;
  // Starting a plan that is about to change, or changing the one that starts, would mix two workouts
  const isBusy = isStarting || isRefreshing;
  const isLocked = !isWaiting && treadmill !== 'connected';
  return html`
    <main class=${isLocked ? 'before-workout before-workout-locked' : 'before-workout'}>
      <h2 class="plan-name">${plan.name}</h2>
      <div class="plan-duration" role="group" aria-label="Czas treningu">${formatDuration(plan.durationS)}</div>
      <${PlanSource} ...${props} isBusy=${isBusy} />
      <${PlanPhases} steps=${plan.steps} />
      <${PlanLimits} ...${limits} />
      ${problem && html`<p class="plan-problem" role="alert">${problem}</p>`}
      ${isWaiting && !problem && html`<${BeltInstruction} />`}
      <${PlanButtons} ...${props} isBusy=${isBusy} />
    </main>`;
}

function PlanSource({ plan, isWaiting, isRefreshing, isBusy, onRefresh }) {
  if (!isWaiting) {
    return html`
      <${RefreshButton} plan=${plan} isRefreshing=${isRefreshing} isDisabled=${isBusy} onTap=${onRefresh} />`;
  }
  return plan.fetchedAt ? html`<p class="plan-source">${planSourceText(plan)}</p>` : null;
}

function RefreshButton({ plan, isRefreshing, isDisabled, onTap }) {
  return html`
    <button type="button" class="plan-source plan-refresh" disabled=${isDisabled} onClick=${onTap}>
      ${isRefreshing ? 'Pobieranie…' : planSourceText(plan)}
    </button>`;
}

function planSourceText({ fetchedAt }) {
  return `Z Garmina, pobrano o ${fetchedAt}`;
}

function PlanPhases({ steps }) {
  if (steps.length === 0) return null;

  return html`
    <ol class="plan-phases" aria-label="Fazy treningu">
      ${planPhases(steps).map((phase) => html`<${PlanPhase} ...${phase} />`)}
    </ol>`;
}

function PlanPhase({ name, isRun, hrRange, length, widthPx }) {
  return html`
    <li class="plan-phase" style=${{ width: `${widthPx}px` }}>
      <div class=${isRun ? 'phase-block phase-block-run' : 'phase-block'}>${name}</div>
      ${hrRange && html`<span class="phase-number phase-range">${hrRange}</span>`}
      ${length && html`<span class="phase-number phase-length">${length}</span>`}
    </li>`;
}

function PlanLimits({ hrMaxBpm, speedMaxKmh }) {
  return html`
    <${CornerNumber} side="left" label="Limit tętna" Icon=${HeartIcon} value=${hrMaxBpm} unit="maks. bpm" />
    <${CornerNumber} side="right" label="Limit prędkości" Icon=${GaugeIcon} value=${speedMaxKmh} unit="maks. km/h" />`;
}

function BeltInstruction() {
  return html`
    <p class="belt-instruction">Uruchom pas na bieżni</p>
    <p class="belt-explanation">Czas ruszy razem z pasem</p>`;
}

function PlanButtons(props) {
  const { isWaiting, isCancelling, onCancel, treadmill, onSearch, isBusy, isStartLocked, onStart } = props;
  if (isWaiting) return html`<${CancelButton} isDisabled=${isCancelling} onTap=${onCancel} />`;
  if (treadmill === 'connected') {
    return html`<${StartButton} isDisabled=${isBusy || isStartLocked} onTap=${onStart} />`;
  }
  return html`
    <${SearchButton} treadmill=${treadmill} onTap=${onSearch} />
    <${LockedStartButton} />`;
}

function CancelButton({ isDisabled, onTap }) {
  return html`
    <${MainButton}
      class="main-button main-button-cancel"
      Icon=${CancelIcon}
      label="Anuluj"
      isDisabled=${isDisabled}
      onTap=${onTap}
    />`;
}

function StartButton({ isDisabled, onTap }) {
  return html`
    <${MainButton}
      class="main-button main-button-start"
      Icon=${PlayIcon}
      label="Rozpocznij"
      isDisabled=${isDisabled}
      onTap=${onTap}
    />`;
}

function SearchButton({ treadmill, onTap }) {
  return html`
    <${MainButton}
      class="main-button main-button-search"
      Icon=${SearchIcon}
      label=${SEARCH_LABELS[treadmill]}
      isDisabled=${treadmill !== 'missing'}
      onTap=${onTap}
    />`;
}

function LockedStartButton() {
  return html`
    <${MainButton} class="main-button main-button-locked" Icon=${PlayIcon} label="Rozpocznij" isDisabled=${true} />`;
}

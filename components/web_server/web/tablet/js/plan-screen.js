// plan.fetchedAt is empty for a workout that did not come from this tablet. Without onStart the
// workout is already started, so there is no button. limits are ready texts.
function PlanScreen({ plan, limits, isStarting, onStart }) {
  return html`
    <main class="before-workout">
      <h2 class="plan-name">${plan.name}</h2>
      <div class="plan-duration" role="group" aria-label="Czas treningu">${formatDuration(plan.durationS)}</div>
      ${plan.fetchedAt && html`<p class="plan-source">Z Garmina, pobrano o ${plan.fetchedAt}</p>`}
      <${PlanPhases} steps=${plan.steps} />
      <${PlanLimits} ...${limits} />
      ${onStart && html`
        <${MainButton}
          class="main-button main-button-start"
          Icon=${PlayIcon}
          label="Rozpocznij"
          isDisabled=${isStarting}
          onTap=${onStart}
        />`}
    </main>`;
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

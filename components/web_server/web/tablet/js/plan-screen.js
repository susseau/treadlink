// plan.fetchedAt is empty for a workout that did not come from this tablet. Without onStart the
// workout is already started, so there is no button. limits are ready texts.
function PlanScreen({ plan, limits, isStarting, onStart }) {
  const phases = planPhases(plan.steps);
  return html`
    <main class="before-workout">
      <h2 class="plan-name">${plan.name}</h2>
      <div class="plan-duration" role="group" aria-label="Czas treningu">${formatDuration(plan.durationS)}</div>
      ${plan.fetchedAt && html`<p class="plan-source">Z Garmina, pobrano o ${plan.fetchedAt}</p>`}
      ${phases.length > 0 && html`
        <ol class="plan-phases" aria-label="Fazy treningu">
          ${phases.map((phase) => html`<${PlanPhase} ...${phase} />`)}
        </ol>`}
      <${CornerNumber} side="left" label="Limit tętna" Icon=${HeartIcon} value=${limits.hrMaxBpm} unit="maks. bpm" />
      <${CornerNumber}
        side="right"
        label="Limit prędkości"
        Icon=${GaugeIcon}
        value=${limits.speedMaxKmh}
        unit="maks. km/h"
      />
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

function PlanPhase({ name, isRun, hrRange, length, widthPx }) {
  return html`
    <li class="plan-phase" style=${{ width: `${widthPx}px` }}>
      <div class=${isRun ? 'phase-block phase-block-run' : 'phase-block'}>${name}</div>
      ${hrRange && html`<span class="phase-number phase-range">${hrRange}</span>`}
      ${length && html`<span class="phase-number phase-length">${length}</span>`}
    </li>`;
}

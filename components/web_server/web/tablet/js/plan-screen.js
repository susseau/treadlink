// plan.fetchedAt is empty for a workout that did not come from this tablet. Without onStart the
// workout is already started, so there is no button.
function PlanScreen({ plan, isStarting, onStart }) {
  return html`
    <main class="before-workout">
      <h2 class="plan-name">${plan.name}</h2>
      <div class="plan-duration" role="group" aria-label="Czas treningu">${formatDuration(plan.durationS)}</div>
      ${plan.fetchedAt && html`<p class="plan-source">Z Garmina, pobrano o ${plan.fetchedAt}</p>`}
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

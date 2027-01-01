// The whole plan above the numbers of the workout, filled up to the present moment
function PlanStrip({ steps, workout }) {
  const blocks = planStripBlocks(steps, workout);
  if (blocks.length === 0) return null;

  return html`
    <ol class="plan-strip" aria-label="Plan treningu">
      ${blocks.map((block) => html`<${PlanBlock} ...${block} />`)}
    </ol>`;
}

function PlanBlock({ time, isRun, length, widthPx, filledPx }) {
  const runClass = isRun ? ' plan-block-run' : '';
  return html`
    <li class=${`plan-block plan-block-${time}${runClass}`} style=${{ width: `${widthPx}px` }}>
      ${time === 'current' && html`
        <div class="plan-block-fill" style=${{ width: `${filledPx}px` }}></div>
        <div class="plan-now" style=${{ left: `${filledPx}px` }}></div>`}
      ${length && html`<span class="plan-minutes">${length}</span>`}
    </li>`;
}

// time is 'past', 'current' or 'future'; filledPx matters only in the current block. The list is empty
// before the plan comes and when the step of the workout is outside it.
function planStripBlocks(steps, { step, step_remaining_s }) {
  const currentStep = steps[step - 1];
  if (!currentStep) return [];

  const doneShare = 1 - step_remaining_s / currentStep.duration_s;
  return planPhases(steps).map(({ isRun, length, widthPx }, index) => ({
    time: blockTime(index + 1, step),
    isRun,
    length,
    widthPx,
    filledPx: widthPx * doneShare,
  }));
}

function blockTime(number, currentNumber) {
  if (number < currentNumber) return 'past';
  return number === currentNumber ? 'current' : 'future';
}

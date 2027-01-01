// The outer size of the dot is 26 px with its 4 px outline
const NOW_DOT_RADIUS_PX = 11;

// The target heart rate of the current phase with the measured heart rate drawn over it. It fills the
// whole .workout, so its units are the pixels of the design.
function PhaseChart({ steps, rows, status }) {
  const { bands, mainLines, dot } = phaseChart({ steps, rows, status });
  if (bands.length === 0) return null;

  return html`
    <svg class="phase-chart" width="1024" height="584" viewBox="0 0 1024 584" role="img" aria-label="Wykres fazy">
      ${bands.map((band) => html`<${PhaseBand} ...${band} />`)}
      ${mainLines.map((points) => html`<polyline class="main-line" points=${points} />`)}
      ${dot && html`<circle class="now-dot" cx=${dot.x} cy=${dot.y} r=${NOW_DOT_RADIUS_PX} />`}
    </svg>`;
}

function PhaseBand({ x, y, width, height, isActive }) {
  const bandClass = isActive ? 'phase-band phase-band-active' : 'phase-band';
  return html`<rect class=${bandClass} x=${x} y=${y} width=${width} height=${height} />`;
}

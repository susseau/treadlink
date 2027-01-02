// The outer size of the dot is 26 px with its 4 px outline
const NOW_DOT_RADIUS_PX = 11;
// Before the right edge of the phase, as in the design
const AVERAGE_LINE_END_X = 716;

// The target heart rate of the current phase and its neighbours with the measured heart rate and pace
// drawn over it, the main one of them as the thick line. It fills the whole .workout, so its units are the
// pixels of the design. Later parts cover the earlier ones.
function PhaseChart({ steps, speedLimits, rows, status, isPaceMain }) {
  const chart = phaseChart({ steps, speedLimits, rows, status, isPaceMain });
  const { bands, ruler, average } = chart;
  if (bands.length === 0) return null;

  const activeBand = bands.find(({ isActive }) => isActive);
  return html`
    <svg class="phase-chart" width="1024" height="584" viewBox="0 0 1024 584" role="img" aria-label="Wykres fazy">
      ${bands.map((band) => html`<${PhaseBand} ...${band} />`)}
      <${BesideBand} band=${activeBand}>
        ${ruler.ticks.map((tick) => html`<${RulerTick} ...${tick} />`)}
      <//>
      <${Measurements} ...${chart} />
      <${BesideBand} band=${activeBand}><${CurrentPhaseTexts} ...${chart} /><//>
      ${average && html`<text class="average-label" x="712" y=${average.y}>${average.text}</text>`}
      ${chart.next && html`
        <${BesideBand} band=${bands[bands.length - 1]}><${NextPhaseTexts} ...${chart.next} /><//>`}
    </svg>`;
}

function PhaseBand({ x, y, width, height, isActive }) {
  const bandClass = isActive ? 'phase-band phase-band-active' : 'phase-band';
  return html`<rect class=${bandClass} x=${x} y=${y} width=${width} height=${height} />`;
}

// For its children y="0" is the upper edge of the band and y="100%" the lower one, while x still counts
// from the left edge of the whole drawing. The styles move them away from the edges.
function BesideBand({ band, children }) {
  return html`<svg class="beside-band" y=${band.y} height=${band.height}>${children}</svg>`;
}

function RulerTick({ x, isLong }) {
  return html`<rect class=${isLong ? 'ruler-tick ruler-tick-long' : 'ruler-tick'} x=${x} y="100%" />`;
}

function Measurements({ thinLines, average, mainLines, dot }) {
  return html`
    ${thinLines.map((points) => html`<polyline class="thin-line" points=${points} />`)}
    ${average && html`
      <line class="average-line" x1=${PHASE_START_X} x2=${AVERAGE_LINE_END_X} y1=${average.y} y2=${average.y} />`}
    ${mainLines.map((points) => html`<polyline class="main-line" points=${points} />`)}
    ${dot && html`<circle class="now-dot" cx=${dot.x} cy=${dot.y} r=${NOW_DOT_RADIUS_PX} />`}`;
}

function CurrentPhaseTexts({ name, hrRange, ruler }) {
  return html`
    <text class="phase-name" x="118" y="0">${name}</text>
    <text class="target-range" x="802" y="0">${hrRange}</text>
    ${ruler.labels.map(({ x, text }) => html`<text class="ruler-label" x=${x} y="100%">${text}</text>`)}`;
}

function NextPhaseTexts({ hrLow, hrHigh, duration }) {
  return html`
    <text class="next-high" x="1008" y="0">${hrHigh}</text>
    <text class="next-duration" x="920" y="50%">${duration}</text>
    <text class="next-low" x="1008" y="100%">${hrLow}</text>`;
}

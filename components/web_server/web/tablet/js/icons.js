const html = htm.bind(preact.h);

const ROUND_LINES = {
  'stroke-width': 2,
  'stroke-linecap': 'round',
  'stroke-linejoin': 'round',
};

// Every indicator icon is placed in this 28 × 28 px box
function IconBox({ isCrossedOut, children }) {
  return html`
    <svg width="28" height="28" viewBox="0 0 28 28" fill="none" stroke="currentColor">
      ${children}
      ${isCrossedOut && html`<path d="M3 3l22 22" stroke-width="3" />`}
    </svg>`;
}

// "wifi" from Lucide
function WifiIcon() {
  return html`
    <svg x="1" y="1" width="26" height="26" viewBox="0 0 24 24" ...${ROUND_LINES}>
      <path d="M12 20h.01" />
      <path d="M2 8.82a15 15 0 0 1 20 0" />
      <path d="M5 12.859a10 10 0 0 1 14 0" />
      <path d="M8.5 16.429a5 5 0 0 1 7 0" />
    </svg>`;
}

function TreadmillIcon() {
  return html`
    <svg x="1" y="3" width="26" height="22" viewBox="0 0 26 22" ...${ROUND_LINES}>
      <path d="M2 20l22 0m-22-5l17 0 3-13-8 0" />
    </svg>`;
}

// "watch" from Lucide
function WatchIcon() {
  return html`
    <svg x="1" y="1" width="26" height="26" viewBox="0 0 24 24" ...${ROUND_LINES}>
      <path d="M12 10v2.2l1.6 1" />
      <path d="m16.13 7.66-.81-4.05a2 2 0 0 0-2-1.61h-2.68a2 2 0 0 0-2 1.61l-.78 4.05" />
      <path d="m7.88 16.36.8 4a2 2 0 0 0 2 1.61h2.72a2 2 0 0 0 2-1.61l.81-4.05" />
      <circle cx="12" cy="12" r="6" />
    </svg>`;
}

function ButtonIcon({ children }) {
  return html`
    <svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" ...${ROUND_LINES}>
      ${children}
    </svg>`;
}

// "moon" from Lucide
function MoonIcon() {
  return html`
    <${ButtonIcon}>
      <path d="M20.985 12.486a9 9 0 1 1-9.473-9.472c.405-.022.617.46.402.803a6 6 0 0 0 8.268 8.268c.344-.215.825-.004.803.401" />
    <//>`;
}

// "sun" from Lucide
function SunIcon() {
  return html`
    <${ButtonIcon}>
      <circle cx="12" cy="12" r="4" />
      <path d="M12 2v2" />
      <path d="M12 20v2" />
      <path d="m4.93 4.93 1.41 1.41" />
      <path d="m17.66 17.66 1.41 1.41" />
      <path d="M2 12h2" />
      <path d="M20 12h2" />
      <path d="m6.34 17.66-1.41 1.41" />
      <path d="m19.07 4.93-1.41 1.41" />
    <//>`;
}

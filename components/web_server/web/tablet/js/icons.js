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

function LucideIcon({ size, children }) {
  return html`
    <svg width=${size} height=${size} viewBox="0 0 24 24" fill="none" stroke="currentColor" ...${ROUND_LINES}>
      ${children}
    </svg>`;
}

// "maximize" from Lucide
function MaximizeIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="M8 3H5a2 2 0 0 0-2 2v3" />
      <path d="M21 8V5a2 2 0 0 0-2-2h-3" />
      <path d="M3 16v3a2 2 0 0 0 2 2h3" />
      <path d="M16 21h3a2 2 0 0 0 2-2v-3" />
    <//>`;
}

// "minimize" from Lucide
function MinimizeIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="M8 3v3a2 2 0 0 1-2 2H3" />
      <path d="M21 8h-3a2 2 0 0 1-2-2V3" />
      <path d="M3 16h3a2 2 0 0 1 2 2v3" />
      <path d="M16 21v-3a2 2 0 0 1 2-2h3" />
    <//>`;
}

// "moon" from Lucide
function MoonIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="M20.985 12.486a9 9 0 1 1-9.473-9.472c.405-.022.617.46.402.803a6 6 0 0 0 8.268 8.268c.344-.215.825-.004.803.401" />
    <//>`;
}

// "sun" from Lucide
function SunIcon() {
  return html`
    <${LucideIcon} size=${24}>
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

// "timer" from Lucide
function TimerIcon() {
  return html`
    <${LucideIcon} size=${26}>
      <line x1="10" x2="14" y1="2" y2="2" />
      <line x1="12" x2="15" y1="14" y2="11" />
      <circle cx="12" cy="14" r="8" />
    <//>`;
}

// "flag" from Lucide
function FlagIcon() {
  return html`
    <${LucideIcon} size=${26}>
      <path d="M4 22V4a1 1 0 0 1 .4-.8A6 6 0 0 1 8 2c3 0 5 2 7.333 2q2 0 3.067-.8A1 1 0 0 1 20 4v10a1 1 0 0 1-.4.8A6 6 0 0 1 16 16c-3 0-5-2-8-2a6 6 0 0 0-4 1.528" />
    <//>`;
}

// "route" from Lucide
function RouteIcon() {
  return html`
    <${LucideIcon} size=${26}>
      <path d="M9 5h8.5a1 1 0 0 1 0 7h-11a1 1 0 0 0 0 7H15" />
      <circle cx="18" cy="19" r="3" />
      <circle cx="6" cy="5" r="3" />
    <//>`;
}

// "footprints" from Lucide
function FootprintsIcon() {
  return html`
    <${LucideIcon} size=${26}>
      <path d="M4 16v-2.38C4 11.5 2.97 10.5 3 8c.03-2.72 1.49-6 4.5-6C9.37 2 10 3.8 10 5.5c0 3.11-2 5.66-2 8.68V16a2 2 0 1 1-4 0" />
      <path d="M20 20v-2.38c0-2.12 1.03-3.12 1-5.62-.03-2.72-1.49-6-4.5-6C14.63 6 14 7.8 14 9.5c0 3.11 2 5.66 2 8.68V20a2 2 0 1 0 4 0" />
      <path d="M16 17h4" />
      <path d="M4 13h4" />
    <//>`;
}

// "trending-up" from Lucide
function TrendingUpIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="M16 7h6v6" />
      <path d="m22 7-8.5 8.5-5-5L2 17" />
    <//>`;
}

// "gauge" from Lucide
function GaugeIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="m12 14 4-4" />
      <path d="M3.34 19a10 10 0 1 1 17.32 0" />
    <//>`;
}

// "heart" from Lucide
function HeartIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="M2 9.5a5.5 5.5 0 0 1 9.591-3.676.56.56 0 0 0 .818 0A5.49 5.49 0 0 1 22 9.5c0 2.29-1.5 4-3 5.5l-5.492 5.313a2 2 0 0 1-3 .019L5 15c-1.5-1.5-3-3.2-3-5.5" />
    <//>`;
}

// "arrow-left-right" from Lucide
function SwapIcon() {
  return html`
    <${LucideIcon} size=${24}>
      <path d="M8 3 4 7l4 4" />
      <path d="M4 7h16" />
      <path d="m16 21 4-4-4-4" />
      <path d="M20 17H4" />
    <//>`;
}

// "download" from Lucide
function DownloadIcon() {
  return html`
    <${LucideIcon} size=${32}>
      <path d="M12 15V3" />
      <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />
      <path d="m7 10 5 5 5-5" />
    <//>`;
}

// "refresh-cw" from Lucide
function RefreshIcon() {
  return html`
    <${LucideIcon} size=${32}>
      <path d="M3 12a9 9 0 0 1 9-9 9.75 9.75 0 0 1 6.74 2.74L21 8" />
      <path d="M21 3v5h-5" />
      <path d="M21 12a9 9 0 0 1-9 9 9.75 9.75 0 0 1-6.74-2.74L3 16" />
      <path d="M8 16H3v5" />
    <//>`;
}

// "play" from Lucide
function PlayIcon() {
  return html`
    <${LucideIcon} size=${32}>
      <path d="M5 5a2 2 0 0 1 3.008-1.728l11.997 6.998a2 2 0 0 1 .003 3.458l-12 7A2 2 0 0 1 5 19z" />
    <//>`;
}

// "x" from Lucide
function CancelIcon() {
  return html`
    <${LucideIcon} size=${32}>
      <path d="M18 6 6 18" />
      <path d="m6 6 12 12" />
    <//>`;
}

// "search" from Lucide
function SearchIcon() {
  return html`
    <${LucideIcon} size=${32}>
      <path d="m21 21-4.34-4.34" />
      <circle cx="11" cy="11" r="8" />
    <//>`;
}

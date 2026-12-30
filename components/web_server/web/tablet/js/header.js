const INDICATORS = [
  { device: 'wifi', name: 'Wi-Fi', Icon: WifiIcon },
  { device: 'treadmill', name: 'Bieżnia', Icon: TreadmillIcon },
  { device: 'watch', name: 'Zegarek', Icon: WatchIcon },
];

const STATE_NAMES = {
  ok: 'połączone',
  connecting: 'łączenie',
  problem: 'brak połączenia',
};

// connections is empty until the first status arrives, and has only wifi when no status ever came
function Header({ title, connections, fullScreen, onToggleFullScreen, theme, onToggleTheme, clock }) {
  const shown = INDICATORS.filter(({ device }) => device in connections);
  return html`
    <header class="header">
      <h1 class="header-title">${title}</h1>
      <div class="header-side">
        <div class="indicators">
          ${shown.map(({ device, name, Icon }) => html`
            <${Indicator} key=${device} name=${name} Icon=${Icon} state=${connections[device]} />`)}
        </div>
        <div class="switches-and-clock">
          ${fullScreen !== 'unavailable' && html`
            <${FullScreenSwitch} isOn=${fullScreen === 'on'} onToggle=${onToggleFullScreen} />`}
          <${ThemeSwitch} theme=${theme} onToggle=${onToggleTheme} />
          <div class="clock">${clock}</div>
        </div>
      </div>
    </header>`;
}

function Indicator({ name, Icon, state }) {
  const isProblem = state === 'problem';
  return html`
    <div
      class=${isProblem ? 'indicator indicator-problem' : 'indicator'}
      role="img"
      aria-label=${`${name}: ${STATE_NAMES[state]}`}
    >
      <${IconBox} isCrossedOut=${isProblem}><${Icon} /><//>
      ${state !== 'ok' && html`<span>${name}</span>`}
    </div>`;
}

function FullScreenSwitch({ isOn, onToggle }) {
  return html`
    <button
      type="button"
      class="header-switch"
      aria-label=${isOn ? 'Wyłącz pełny ekran' : 'Włącz pełny ekran'}
      onClick=${onToggle}
    >
      <${isOn ? MinimizeIcon : MaximizeIcon} />
    </button>`;
}

function ThemeSwitch({ theme, onToggle }) {
  const isDark = theme === 'dark';
  return html`
    <button
      type="button"
      class="header-switch"
      aria-label=${isDark ? 'Włącz jasny motyw' : 'Włącz ciemny motyw'}
      onClick=${onToggle}
    >
      <${isDark ? SunIcon : MoonIcon} />
    </button>`;
}

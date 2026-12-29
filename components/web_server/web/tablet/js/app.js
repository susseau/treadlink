let connections = {};

renderApp();
startStatusPolling({ onStatus: showStatus });

function showStatus(status) {
  connections = connectionStates(status);
  renderApp();
}

function switchTheme() {
  toggleTheme();
  renderApp();
}

// A rendering bug must not stop the caller, e.g. status polling
function renderApp() {
  try {
    const header = html`
      <${Header} connections=${connections} theme=${currentTheme()} onToggleTheme=${switchTheme} />`;
    preact.render(header, document.getElementById('app'));
  } catch (error) {
    console.error('Tablet page render failed', error);
  }
}

let connections = {};

renderApp();
startStatusPolling({ onStatus: showStatus });

function showStatus(status) {
  connections = connectionStates(status);
  renderApp();
}

// A rendering bug must not stop the caller, e.g. status polling
function renderApp() {
  try {
    preact.render(html`<${Header} connections=${connections} />`, document.getElementById('app'));
  } catch (error) {
    console.error('Tablet page render failed', error);
  }
}

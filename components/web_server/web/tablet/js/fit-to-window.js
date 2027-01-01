// The size of #app in tablet.css
const PAGE_WIDTH = 1024;
const PAGE_HEIGHT = 640;

// Shrinks the whole page while the window is smaller, e.g. because of the browser's address bar
function keepPageFittedToWindow() {
  fitPageToWindow();
  // Not the resize event: after a switch to the full screen the page could keep the scale of the lower window
  new ResizeObserver(fitPageToWindow).observe(document.documentElement);
}

function fitPageToWindow() {
  // Unlike innerWidth and innerHeight, these do not change when the user zooms with two fingers
  const { clientWidth, clientHeight } = document.documentElement;
  const scale = Math.min(clientWidth / PAGE_WIDTH, clientHeight / PAGE_HEIGHT, 1);
  document.getElementById('app').style.transform = `scale(${scale})`;
}

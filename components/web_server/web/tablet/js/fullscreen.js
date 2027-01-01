// 'unavailable' in a browser that never allows the full screen
function fullScreenState() {
  if (!document.fullscreenEnabled) return 'unavailable';
  return document.fullscreenElement ? 'on' : 'off';
}

// The page learns the new state from the fullscreenchange event, as after Android's own exit gesture
async function toggleFullScreen() {
  if (fullScreenState() === 'off') return enterFullScreen();

  try {
    await document.exitFullscreen();
  } catch (error) {
    console.error('Full screen not left', error);
  }
}

// Works only right in the handling of a touch, because otherwise the browser refuses. A refusal ends
// here, so the caller can go on without waiting.
async function enterFullScreen() {
  if (fullScreenState() !== 'off') return;

  try {
    await document.documentElement.requestFullscreen();
  } catch (error) {
    console.error('Full screen not entered', error);
  }
}

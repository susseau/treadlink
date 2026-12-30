// 'unavailable' in a browser that never allows the full screen
function fullScreenState() {
  if (!document.fullscreenEnabled) return 'unavailable';
  return document.fullscreenElement ? 'on' : 'off';
}

// The page learns the new state from the fullscreenchange event, as after Android's own exit gesture
async function toggleFullScreen() {
  try {
    if (fullScreenState() === 'on') await document.exitFullscreen();
    else await document.documentElement.requestFullscreen();
  } catch (error) {
    console.error('Full screen not switched', error);
  }
}

async function fetchGarminWorkout() {
  const workout = await readGarminWorkout();
  if (!workout) {
    showToast('Brak połączenia z usługą Garmin', false);
    return;
  }
  // No indentation: the device accepts at most 4096 B, and 64 indented steps are longer
  $('wk-steps-json').value = JSON.stringify(workout);
  renderWorkoutPreview();
}

// Resolves to today's workout, or to null when the service gave none the panel can show
async function readGarminWorkout() {
  try {
    const r = await fetch($('cfg-garmin-url').value + '/api/workout/today');
    if (!r.ok) return null;
    const workout = await r.json();
    return hasWorkoutShape(workout) ? workout : null;
  } catch(e) {
    return null;
  }
}

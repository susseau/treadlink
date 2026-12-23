const WORKOUT_VIEWS = {
  armed:    {label: 'Czekam na start pasa', tone: 'normal'},
  running:  {label: 'Reguluję',             tone: 'normal'},
  hr_lost:  {label: 'Brak tętna',           tone: 'warn'},
  hr_high:  {label: 'Tętno za wysokie',     tone: 'warn'},
  stopped:  {label: 'Zatrzymano: tętno',    tone: 'alarm'},
  finished: {label: 'Koniec',               tone: 'normal'}
};

const WORKOUT_START_ERRORS = {
  invalid_workout: 'Nieprawidłowy trening: sprawdź zakresy, czasy i limit tętna',
  body_too_large: 'Trening jest za długi: skróć tekst do 4096 bajtów',
  no_control: 'Brak sterowania bieżnią',
  workout_active: 'Trening już trwa'
};

const WORKOUT_JUMP_LABELS = {
  boost: 'z nadbiciem',
  direct: 'wprost'
};

const WORKOUT_TEXT_KEY = 'treadlink-workout-json';

function renderWorkout(w, liveHr, liveSpeedKmh) {
  const active = w.state !== 'idle';
  $('workout-live').classList.toggle('show', active);
  if (!active) return;

  const view = WORKOUT_VIEWS[w.state];
  $('wk-state').textContent = view.label;
  $('wk-state').className = 'wk-state ' + view.tone;
  $('wk-hr').textContent = liveHr > 0 ? liveHr : '--';
  $('wk-range').textContent = w.hr_low + '–' + w.hr_high;
  $('wk-speed').textContent = liveSpeedKmh.toFixed(1);
  $('wk-remaining').textContent = formatElapsed(w.remaining_s);
  renderWorkoutStep(w);
}

function renderWorkoutStep(w) {
  const isMultiStep = w.step_count > 1;
  $('workout-live').classList.toggle('multi-step', isMultiStep);
  ['wk-step', 'wk-step-remaining', 'wk-next'].forEach(id => {
    $(id).style.display = isMultiStep ? '' : 'none';
  });
  if (!isMultiStep) return;

  $('wk-step').textContent = describeStepPosition(w);
  $('wk-step-remaining').textContent = formatElapsed(w.step_remaining_s);
  $('wk-next').textContent = 'Dalej: ' + describeNextStep(w);
}

function describeStepPosition(w) {
  const position = 'Krok ' + w.step + '/' + w.step_count;
  return w.repeat === null ? position : position + ' · powt. ' + w.repeat + '/' + w.repeat_count;
}

function describeNextStep(w) {
  if (w.next_duration_s === null) return 'koniec';
  return describeWorkoutStep({hr_low: w.next_hr_low, hr_high: w.next_hr_high, duration_s: w.next_duration_s});
}

async function startWorkout() {
  const body = {
    steps: [{
      hr_low: parseInt($('wk-hr-low').value),
      hr_high: parseInt($('wk-hr-high').value),
      duration_s: parseInt($('wk-minutes').value) * 60
    }]
  };
  await sendWorkout(JSON.stringify(body));
}

async function startWorkoutFromText() {
  const text = $('wk-steps-json').value;
  const started = await sendWorkout(text);
  if (started) saveWorkoutText(text);
}

// Resolves to true when the device accepted the workout
async function sendWorkout(body) {
  try {
    const r = await fetch('/api/workout/start', {
      method:'POST', headers:{'Content-Type':'application/json'},
      body: body
    });
    const d = await r.json();
    if (d.error) {
      showToast(WORKOUT_START_ERRORS[d.error] || 'Nie udało się rozpocząć treningu', false);
      return false;
    }
    poll();
    return true;
  } catch(e) {
    showToast('Brak połączenia z urządzeniem', false);
    return false;
  }
}

function saveWorkoutText(text) {
  try {
    localStorage.setItem(WORKOUT_TEXT_KEY, text);
  } catch(e) {
    // Blocked or full storage only costs the text after a reload; the workout has started
    console.warn('Workout text not saved', e);
  }
}

function restoreWorkoutText() {
  $('wk-steps-json').value = readSavedWorkoutText();
  renderWorkoutPreview();
}

function readSavedWorkoutText() {
  try {
    return localStorage.getItem(WORKOUT_TEXT_KEY) || '';
  } catch(e) {
    // Blocked storage must not stop the rest of the panel from loading
    console.warn('Workout text not restored', e);
    return '';
  }
}

function renderWorkoutPreview() {
  const text = $('wk-steps-json').value;
  const parsed = parseWorkoutText(text);
  $('wk-steps-start').disabled = !parsed.ok;
  if (text.trim() === '') {
    $('wk-steps-preview').textContent = '';
    return;
  }
  $('wk-steps-preview').textContent = parsed.ok ? describeWorkout(parsed.plan) : 'Nieprawidłowy trening';
}

// The rules come from the device parser, components/api_json/workout_plan_json.c. The panel checks
// only the shape on purpose: ranges, limits and whole numbers in steps are left to the device
function parseWorkoutText(text) {
  let plan;
  try {
    plan = JSON.parse(text);
  } catch(e) {
    return {ok: false};
  }
  return hasWorkoutShape(plan) ? {ok: true, plan} : {ok: false};
}

function hasWorkoutShape(plan) {
  return isKnownJump(plan?.jump)
    && isFilledList(plan?.steps)
    && plan.steps.every(item => isWorkoutGroup(item) ? hasGroupShape(item) : hasStepShape(item));
}

function isKnownJump(jump) {
  return jump === undefined || Object.keys(WORKOUT_JUMP_LABELS).includes(jump);
}

function isFilledList(list) {
  return Array.isArray(list) && list.length > 0;
}

function isWorkoutGroup(item) {
  return item?.repeat !== undefined;
}

function hasGroupShape(group) {
  return Number.isInteger(group.repeat) && group.repeat >= 1
    && isFilledList(group.steps)
    && group.steps.every(step => !isWorkoutGroup(step) && hasStepShape(step));
}

function hasStepShape(step) {
  return ['hr_low', 'hr_high', 'duration_s'].every(key => typeof step?.[key] === 'number');
}

function describeWorkout(plan) {
  return [
    ...describeWorkoutHeading(plan),
    describeWorkoutItems(plan.steps),
    'Kroki: ' + sumWorkoutSteps(plan.steps, () => 1),
    'Czas: ' + formatElapsed(sumWorkoutSteps(plan.steps, step => step.duration_s)),
    'Skok: ' + WORKOUT_JUMP_LABELS[plan.jump || 'boost']
  ].join('\n');
}

// The name and the date that are present, as one row; an empty list when there is neither
function describeWorkoutHeading(plan) {
  const labels = [plan.name, plan.date].filter(label => typeof label === 'string' && label !== '');
  return labels.length > 0 ? [labels.join(' · ')] : [];
}

function describeWorkoutItems(items) {
  return items.map(item => isWorkoutGroup(item)
    ? item.repeat + '× (' + describeWorkoutItems(item.steps) + ')'
    : describeWorkoutStep(item)
  ).join(', ');
}

function describeWorkoutStep(step) {
  return step.hr_low + '–' + step.hr_high + ' · ' + formatElapsed(step.duration_s);
}

// Multiplies instead of expanding the groups, because a pasted repeat can be huge
function sumWorkoutSteps(items, valueOfStep) {
  return items.reduce((sum, item) => sum + (isWorkoutGroup(item)
    ? item.repeat * sumWorkoutSteps(item.steps, valueOfStep)
    : valueOfStep(item)), 0);
}

async function stopWorkout() {
  try {
    await fetch('/api/workout/stop', {method:'POST'});
    poll();
  } catch(e) { showToast('Brak połączenia z urządzeniem', false); }
}

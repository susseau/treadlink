// Tests the workout form and the live workout view of the panel in components/web_server/web:
// index.html with the js/ scripts from app.js.list.
// Run: node --test tools/panel_workout.test.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
import { GROUP_STEP, NO_NEXT_STEP, loadPanel } from './panel_harness.mjs';

const STORAGE_KEY = 'treadlink-workout-json';

const EXAMPLE = `{
  "jump": "boost",
  "steps": [
    { "hr_low": 115, "hr_high": 138, "duration_s": 420 },
    {
      "repeat": 3,
      "steps": [
        { "hr_low": 138, "hr_high": 148, "duration_s": 480 },
        { "hr_low": 115, "hr_high": 138, "duration_s": 180 }
      ]
    }
  ]
}`;

const STEP = '{ "hr_low": 115, "hr_high": 138, "duration_s": 420 }';

// Answers the workout start and leaves every other request pending
function recordingFetch(requests, answer = { status: 'armed' }) {
  return (url, options) => {
    requests.push({ url, options });
    if (url !== '/api/workout/start') return new Promise(() => {});
    return Promise.resolve({ json: async () => answer });
  };
}

function workoutStarts(requests) {
  return requests.filter(({ url }) => url === '/api/workout/start');
}

function pasteWorkout({ context, getElementById }, text) {
  getElementById('wk-steps-json').value = text;
  context.renderWorkoutPreview();
}

function assertPreview({ getElementById }, fragments) {
  const preview = getElementById('wk-steps-preview').textContent;
  for (const fragment of fragments) {
    assert.ok(preview.includes(fragment), `no "${fragment}" in "${preview}"`);
  }
}

function assertExamplePreview(panel) {
  assertPreview(panel, [
    '115–138 · 7:00, 3× (138–148 · 8:00, 115–138 · 3:00)',
    'Kroki: 7',
    'Czas: 40:00',
    'Skok: z nadbiciem',
  ]);
  assert.equal(panel.getElementById('wk-steps-start').disabled, false);
}

test('formularz wysyła jeden krok', async () => {
  const requests = [];
  const { context, getElementById } = loadPanel({ fetch: recordingFetch(requests) });
  getElementById('wk-hr-low').value = '117';
  getElementById('wk-hr-high').value = '137';
  getElementById('wk-minutes').value = '10';

  await context.startWorkout();

  const starts = workoutStarts(requests);
  assert.equal(starts.length, 1);
  assert.equal(starts[0].options.method, 'POST');
  assert.deepEqual(JSON.parse(starts[0].options.body), {
    steps: [{ hr_low: 117, hr_high: 137, duration_s: 600 }],
  });
});

test('podgląd przykładu', () => {
  const panel = loadPanel();
  pasteWorkout(panel, EXAMPLE);
  assertExamplePreview(panel);
});

test('podgląd skoku wprost', () => {
  const panel = loadPanel();
  pasteWorkout(panel, `{ "jump": "direct", "steps": [${STEP}] }`);
  assertPreview(panel, ['Skok: wprost']);
  pasteWorkout(panel, `{ "steps": [${STEP}] }`);
  assertPreview(panel, ['Skok: z nadbiciem']);
});

test('błędny tekst wyłącza przycisk', () => {
  const invalidTexts = {
    'not JSON': 'abc',
    'a list': '[]',
    'no steps': '{}',
    'empty steps': '{ "steps": [] }',
    'empty group': '{ "steps": [{ "repeat": 2, "steps": [] }] }',
    'group in a group': `{ "steps": [{ "repeat": 2, "steps": [{ "repeat": 2, "steps": [${STEP}] }] }] }`,
    'repeat 0': `{ "steps": [{ "repeat": 0, "steps": [${STEP}] }] }`,
    'repeat 1.5': `{ "steps": [{ "repeat": 1.5, "steps": [${STEP}] }] }`,
    'no duration_s': '{ "steps": [{ "hr_low": 115, "hr_high": 138 }] }',
    'hr_low as text': '{ "steps": [{ "hr_low": "115", "hr_high": 138, "duration_s": 420 }] }',
    'unknown jump': `{ "jump": "fast", "steps": [${STEP}] }`,
  };
  for (const [name, text] of Object.entries(invalidTexts)) {
    const panel = loadPanel();
    pasteWorkout(panel, text);
    assert.equal(panel.getElementById('wk-steps-preview').textContent, 'Nieprawidłowy trening', name);
    assert.equal(panel.getElementById('wk-steps-start').disabled, true, name);
  }
});

test('puste pole', () => {
  const panel = loadPanel();
  pasteWorkout(panel, '');
  assert.equal(panel.getElementById('wk-steps-preview').textContent, '');
  assert.equal(panel.getElementById('wk-steps-start').disabled, true);
});

test('zakresy zostają urządzeniu', () => {
  const panel = loadPanel();
  pasteWorkout(panel, '{ "steps": [{ "hr_low": 115, "hr_high": 300, "duration_s": 10 }] }');
  assertPreview(panel, ['115–300 · 0:10', 'Kroki: 1', 'Czas: 0:10']);
  assert.equal(panel.getElementById('wk-steps-start').disabled, false);
});

test('nieznane pola są pomijane', () => {
  const panel = loadPanel();
  pasteWorkout(panel, `{
    "name": "Interwały",
    "steps": [
      { "hr_low": 115, "hr_high": 138, "duration_s": 420, "note": { "pace": 5.5 } },
      {
        "repeat": 3,
        "hr_low": "115",
        "note": [1.5],
        "steps": [
          { "hr_low": 138, "hr_high": 148, "duration_s": 480 },
          { "hr_low": 115, "hr_high": 138, "duration_s": 180, "note": null }
        ]
      }
    ]
  }`);
  assertExamplePreview(panel);
});

test('start wysyła wklejony tekst', async () => {
  const requests = [];
  const saved = new Map();
  const panel = loadPanel({
    fetch: recordingFetch(requests),
    localStorage: { getItem: () => null, setItem: (key, value) => saved.set(key, value) },
  });
  pasteWorkout(panel, EXAMPLE);

  await panel.context.startWorkoutFromText();

  const starts = workoutStarts(requests);
  assert.equal(starts.length, 1);
  assert.equal(starts[0].options.method, 'POST');
  assert.equal(starts[0].options.body, EXAMPLE);
  assert.equal(saved.get(STORAGE_KEY), EXAMPLE);
});

test('odrzucony start nie zapisuje tekstu', async () => {
  const saved = new Map();
  const panel = loadPanel({
    fetch: recordingFetch([], { error: 'invalid_workout' }),
    localStorage: { getItem: () => null, setItem: (key, value) => saved.set(key, value) },
  });
  pasteWorkout(panel, EXAMPLE);

  await panel.context.startWorkoutFromText();

  assert.equal(
    panel.getElementById('toast').textContent,
    'Nieprawidłowy trening: sprawdź zakresy, czasy i limit tętna',
  );
  assert.equal(saved.size, 0);
});

test('za długi tekst ma własny komunikat', async () => {
  const saved = new Map();
  const panel = loadPanel({
    fetch: recordingFetch([], { error: 'body_too_large' }),
    localStorage: { getItem: () => null, setItem: (key, value) => saved.set(key, value) },
  });
  pasteWorkout(panel, EXAMPLE);

  await panel.context.startWorkoutFromText();

  assert.equal(
    panel.getElementById('toast').textContent,
    'Trening jest za długi: skróć tekst do 4096 bajtów',
  );
  assert.equal(saved.size, 0);
});

test('tekst wraca po odświeżeniu', () => {
  const panel = loadPanel({
    localStorage: { getItem: (key) => (key === STORAGE_KEY ? EXAMPLE : null), setItem() {} },
  });
  assert.equal(panel.getElementById('wk-steps-json').value, EXAMPLE);
  assertExamplePreview(panel);
});

test('brak localStorage nie psuje panelu', async () => {
  const requests = [];
  const refuse = () => { throw new Error('storage is blocked'); };
  const panel = loadPanel({
    fetch: recordingFetch(requests),
    localStorage: { getItem: refuse, setItem: refuse },
  });
  pasteWorkout(panel, EXAMPLE);

  await panel.context.startWorkoutFromText();

  assert.equal(workoutStarts(requests).length, 1);
  assert.equal(panel.getElementById('toast').textContent, '');
});

function showWorkout(workout) {
  const panel = loadPanel();
  panel.context.renderWorkout(workout, 142, 8.5);
  return panel;
}

test('krok w grupie', () => {
  const { getElementById } = showWorkout(GROUP_STEP);
  assert.equal(getElementById('wk-step').textContent, 'Krok 4/7 · powt. 2/3');
  assert.equal(getElementById('wk-step-remaining').textContent, '1:35');
  assert.equal(getElementById('wk-next').textContent, 'Dalej: 115–138 · 3:00');
});

test('krok poza grupą', () => {
  const { getElementById } = showWorkout({
    ...GROUP_STEP,
    step: 1,
    repeat: null,
    repeat_count: null,
  });
  assert.equal(getElementById('wk-step').textContent, 'Krok 1/7');
});

test('ostatni krok', () => {
  const { getElementById } = showWorkout({ ...GROUP_STEP, step: 7, repeat: 3, ...NO_NEXT_STEP });
  assert.equal(getElementById('wk-next').textContent, 'Dalej: koniec');
});

test('trening jednokrokowy bez zmian', () => {
  const { getElementById } = showWorkout({
    ...GROUP_STEP,
    step: 1,
    step_count: 1,
    repeat: null,
    repeat_count: null,
    ...NO_NEXT_STEP,
  });
  for (const id of ['wk-step', 'wk-step-remaining', 'wk-next']) {
    assert.equal(getElementById(id).style.display, 'none', id);
  }
});

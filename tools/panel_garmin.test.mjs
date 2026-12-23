// Tests fetching today's Garmin workout into the steps preview of
// components/web_server/web/index.html. Nothing to clean up: the panel runs on a fake DOM.
// Run: node --test tools/panel_garmin.test.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
import { html, loadPanel } from './panel_harness.mjs';

const SERVICE_URL = 'https://garmin.example.com';

const BASE_WORKOUT = {
  name: 'Baza',
  date: '2026-12-23',
  steps: [{ hr_low: 115, hr_high: 138, duration_s: 2580 }],
};

// Answers only today's workout of the Garmin service and leaves every other request pending
function garminServiceFetch(requests, workout) {
  return (url, options) => {
    requests.push({ url, options });
    if (url !== SERVICE_URL + '/api/workout/today') return new Promise(() => {});
    return Promise.resolve({ ok: true, status: 200, json: async () => workout });
  };
}

function pasteWorkout({ context, getElementById }, workout) {
  getElementById('wk-steps-json').value = JSON.stringify(workout);
  context.renderWorkoutPreview();
}

function previewRows({ getElementById }) {
  return getElementById('wk-steps-preview').textContent.split('\n');
}

function openingTag(id) {
  const tag = html.match(new RegExp(`<[^>]*\\sid="${id}"[^>]*>`));
  assert.ok(tag, `no element with id="${id}"`);
  return tag[0];
}

test('pobrany trening jest w podglądzie i nie startuje', async () => {
  const requests = [];
  const panel = loadPanel({ fetch: garminServiceFetch(requests, BASE_WORKOUT) });
  panel.getElementById('cfg-garmin-url').value = SERVICE_URL;

  await panel.context.fetchGarminWorkout();

  const rows = previewRows(panel);
  assert.equal(rows[0], 'Baza · 2026-12-23');
  assert.ok(rows.includes('115–138 · 43:00'), `no "115–138 · 43:00" in ${JSON.stringify(rows)}`);
  assert.equal(panel.getElementById('wk-steps-start').disabled, false);
  assert.equal(requests.filter(({ url }) => url === '/api/workout/start').length, 0);
});

test('podgląd pokazuje nazwę i datę, które są', () => {
  const steps = [{ hr_low: 115, hr_high: 138, duration_s: 420 }];
  const firstRows = [
    [{ name: 'Tempo', steps }, 'Tempo'],
    [{ date: '2026-12-26', steps }, '2026-12-26'],
    [{ steps }, '115–138 · 7:00'],
    [{ name: 5, steps }, '115–138 · 7:00'],
  ];
  for (const [workout, firstRow] of firstRows) {
    const panel = loadPanel();
    pasteWorkout(panel, workout);
    assert.equal(previewRows(panel)[0], firstRow, JSON.stringify(workout));
  }
});

test('strona ma przycisk i pole adresu', () => {
  assert.ok(openingTag('wk-garmin-fetch').includes('onclick="fetchGarminWorkout()"'));
  openingTag('cfg-garmin-url');
});

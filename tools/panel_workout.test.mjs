// Tests the workout form of components/web_server/web/index.html.
// Run: node --test tools/panel_workout.test.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
import { loadPanel } from './panel_harness.mjs';

// Answers the workout start and leaves every other request pending
function recordingFetch(requests) {
  return (url, options) => {
    requests.push({ url, options });
    if (url !== '/api/workout/start') return new Promise(() => {});
    return Promise.resolve({ json: async () => ({ status: 'armed' }) });
  };
}

test('formularz wysyła jeden krok', async () => {
  const requests = [];
  const { context, getElementById } = loadPanel({ fetch: recordingFetch(requests) });
  getElementById('wk-hr-low').value = '117';
  getElementById('wk-hr-high').value = '137';
  getElementById('wk-minutes').value = '10';

  await context.startWorkout();

  const starts = requests.filter(({ url }) => url === '/api/workout/start');
  assert.equal(starts.length, 1);
  assert.equal(starts[0].options.method, 'POST');
  assert.deepEqual(JSON.parse(starts[0].options.body), {
    steps: [{ hr_low: 117, hr_high: 137, duration_s: 600 }],
  });
});

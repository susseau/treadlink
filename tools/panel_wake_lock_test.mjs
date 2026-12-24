// Tests the Wake Lock block of the panel. Run: node --test tools/panel_wake_lock_test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const script = readFileSync(new URL('../components/web_server/web/js/wake-lock.js', import.meta.url), 'utf8');
const block = script.match(/\/\/ wake-lock:start[\s\S]*?\/\/ wake-lock:end/);

class FakeLock extends EventTarget {
  released = false;

  async release() {
    if (this.released) return;
    this.released = true;
    this.dispatchEvent(new Event('release'));
  }
}

// answers: queued functions that replace the next request() result; by default it grants a new lock
function loadPanel({ withApi = true } = {}) {
  assert.ok(block, 'js/wake-lock.js has no wake-lock block');
  const page = { hidden: false, requests: 0, answers: [], lock: null };
  const wakeLock = {
    request() {
      page.requests++;
      const answer = page.answers.shift();
      if (answer) return answer();
      page.lock = new FakeLock();
      return Promise.resolve(page.lock);
    }
  };
  const navigator = withApi ? { wakeLock } : {};
  const console = { warn() {} };
  const panel = new Function('navigator', 'document', 'console',
    block[0] + '\nreturn { syncWakeLock, held: () => wakeLock };')(navigator, page, console);
  return { page, panel };
}

test('connected treadmill takes the lock once', async () => {
  const { page, panel } = loadPanel();
  await panel.syncWakeLock(true);
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 1);
  assert.equal(panel.held(), page.lock);
});

test('disconnect releases the lock', async () => {
  const { page, panel } = loadPanel();
  await panel.syncWakeLock(true);
  const lock = page.lock;
  await panel.syncWakeLock(false);
  assert.equal(lock.released, true);
  assert.equal(panel.held(), null);
});

test('returning to the tab takes the lock again', async () => {
  const { page, panel } = loadPanel();
  await panel.syncWakeLock(true);
  page.hidden = true;
  await page.lock.release(); // the browser drops the lock with a hidden tab
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 1);
  page.hidden = false;
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 2);
  assert.equal(panel.held(), page.lock);
});

test('refused request is retried on the next status', async () => {
  const { page, panel } = loadPanel();
  page.answers.push(() => Promise.reject(new Error('battery saver')));
  await panel.syncWakeLock(true);
  assert.equal(panel.held(), null);
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 2);
  assert.equal(panel.held(), page.lock);
});

test('disconnect during a pending request releases the granted lock', async () => {
  const { page, panel } = loadPanel();
  let grant;
  page.answers.push(() => new Promise(resolve => { grant = resolve; }));
  const pending = panel.syncWakeLock(true);
  await panel.syncWakeLock(false);
  const lock = new FakeLock();
  grant(lock);
  await pending;
  assert.equal(lock.released, true);
  assert.equal(panel.held(), null);
});

test('browser without Wake Lock API keeps working', async () => {
  const { panel } = loadPanel({ withApi: false });
  await panel.syncWakeLock(true);
  assert.equal(panel.held(), null);
});

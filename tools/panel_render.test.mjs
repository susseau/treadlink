// Tests the panel in components/web_server/web: index.html with the js/ scripts from app.js.list.
// Run: node --test tools/panel_render.test.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
import { html, loadPanel } from './panel_harness.mjs';

const WAITING = 'Czekam na bieżnię\u2026';
const WAITING_STATUS = { treadmill_connected: false, reconnecting: true, treadmill_name: 'Bieżnia' };

const waitingBlock = html.match(/<div id="tm-reconnecting"[\s\S]*?<!-- Connected/)[0];

test('panel script loads', () => {
  const { context } = loadPanel();
  assert.equal(typeof context.renderConnectionStatus, 'function');
  assert.equal(typeof context.renderTreadmillCard, 'function');
});

test('waiting status shows Czekam na bieżnię', () => {
  const { context, getElementById } = loadPanel();
  context.renderConnectionStatus(WAITING_STATUS);
  assert.equal(getElementById('st-tm').textContent, WAITING);
});

test('waiting card shows Czekam na bieżnię', () => {
  const { context, getElementById } = loadPanel();
  context.renderTreadmillCard(WAITING_STATUS);
  assert.equal(getElementById('recon-status').textContent, WAITING);
  assert.equal(getElementById('tm-reconnecting').style.display, '');
});

test('waiting card has no Connect now', () => {
  assert.ok(!waitingBlock.includes('Connect now'));
});

test('waiting card keeps stop and scan', () => {
  assert.ok(waitingBlock.includes('Stop Reconnecting'));
  assert.ok(waitingBlock.includes('Scan for different treadmill'));
});

test('test page carries the styles inline', () => {
  assert.ok(html.includes('<style>'));
  assert.ok(html.includes('.multi-step .wk-row'));
  assert.ok(!html.includes('href="panel.css"'));
});

// Tests the panel in components/web_server/web: index.html with the js/ scripts from app.js.list.
// Run: node --test tools/panel_render.test.mjs
// Cleanup: none needed, every test loads a fresh panel in memory.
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

const STANDING_BELT = { speed_kmh: 0, cadence_spm: 0, distance_m: 420, incline_pct: 0, hr_bpm: 0, elapsed_s: 18 };

test('stopped belt shows pas stoi under speed', () => {
  const { context, getElementById } = loadPanel();
  context.updateDataGrid({ ...STANDING_BELT, belt_stopped: true }, 'live');
  assert.equal(getElementById('src-speed').textContent, 'pas stoi');
  assert.equal(getElementById('val-speed').textContent, '0.0');
  assert.equal(getElementById('val-distance').textContent, 420);
});

test('moving belt clears pas stoi', () => {
  const { context, getElementById } = loadPanel();
  context.updateDataGrid({ ...STANDING_BELT, belt_stopped: true }, 'live');
  context.updateDataGrid({ ...STANDING_BELT, speed_kmh: 3, belt_stopped: false }, 'live');
  assert.equal(getElementById('src-speed').textContent, '');
  assert.equal(getElementById('val-speed').textContent, '3.0');
});

test('status without belt_stopped shows no label', () => {
  const { context, getElementById } = loadPanel();
  context.updateDataGrid(STANDING_BELT, 'live');
  assert.equal(getElementById('src-speed').textContent, '');
});

test('sim source keeps SIM under speed', () => {
  const { context, getElementById } = loadPanel();
  context.updateDataGrid({ ...STANDING_BELT, belt_stopped: true }, 'sim');
  assert.equal(getElementById('src-speed').textContent, 'SIM');
  assert.equal(getElementById('src-distance').textContent, 'SIM');
});

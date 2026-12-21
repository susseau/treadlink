// Tests the panel script of components/web_server/web/index.html.
// Run: node --test tools/panel_render.test.mjs
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const INDEX_HTML = new URL('../components/web_server/web/index.html', import.meta.url);
const WAITING = 'Czekam na bieżnię\u2026';
const WAITING_STATUS = { treadmill_connected: false, reconnecting: true, treadmill_name: 'Bieżnia' };

const html = fs.readFileSync(INDEX_HTML, 'utf8');
const script = html.match(/<script>([\s\S]*)<\/script>/)[1];
const waitingBlock = html.match(/<div id="tm-reconnecting"[\s\S]*?<!-- Connected/)[0];

function fakeElement() {
  const element = {
    style: {},
    dataset: {},
    textContent: '',
    className: '',
    innerHTML: '',
    value: '',
    checked: false,
    appendChild() {},
    addEventListener() {},
  };
  element.classList = { add() {}, remove() {}, toggle() {} };
  return element;
}

function loadPanel() {
  const elements = new Map();
  const getElementById = (id) => {
    if (!elements.has(id)) elements.set(id, fakeElement());
    return elements.get(id);
  };
  const context = vm.createContext({
    document: { getElementById, createElement: fakeElement, addEventListener() {}, hidden: false },
    window: { addEventListener() {} },
    localStorage: { getItem: () => null, setItem() {} },
    fetch: () => new Promise(() => {}),
    setInterval: () => 0,
    clearInterval() {},
    setTimeout: () => 0,
    clearTimeout() {},
  });
  vm.runInContext(script, context);
  return { context, getElementById };
}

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

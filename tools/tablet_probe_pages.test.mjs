// Tests that both tablet probe pages load tools/tablet-probe/ftms-parse.js and decode a
// Treadmill Data notification through it, on a fake DOM and a fake Web Bluetooth treadmill.
// Run: node --test tools/tablet_probe_pages.test.mjs
// Cleanup: none needed, every test loads a fresh page in memory.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const PAGES = new URL('./tablet-probe/', import.meta.url);
const TREADMILL_DATA = 0x2acd;
// Flags 0x0408: incline and elapsed time; speed 3.00 km/h, incline 1.0 %, 18 s
const FRAME = [0x08, 0x04, 0x2c, 0x01, 0x0a, 0x00, 0x00, 0x00, 0x12, 0x00];

const dataView = bytes => new DataView(new Uint8Array(bytes).buffer);

// The page's scripts in document order: a src attribute reads the file, otherwise the inline text
function scriptsOf(page) {
  const html = fs.readFileSync(new URL(page, PAGES), 'utf8');
  return [...html.matchAll(/<script(?: src="([^"]+)")?>([\s\S]*?)<\/script>/g)]
    .map(([, src, inline]) => (src ? fs.readFileSync(new URL(src, PAGES), 'utf8') : inline));
}

function fakeElement() {
  return {
    style: {},
    textContent: '',
    value: '',
    appendChild() {},
    querySelector: fakeElement,
    addEventListener() {},
  };
}

// Every characteristic exists, reads as ones (a non-zero speed range) and keeps its listener
function fakeTreadmill() {
  const listeners = new Map();
  const characteristic = uuid => ({
    uuid: '0000' + uuid.toString(16) + '-0000-1000-8000-00805f9b34fb',
    readValue: async () => dataView(new Array(8).fill(1)),
    addEventListener: (_event, listener) => listeners.set(uuid, listener),
    startNotifications: async () => {},
  });
  const service = { getCharacteristic: async uuid => characteristic(uuid), getCharacteristics: async () => [] };
  const device = { name: 'Bieżnia', addEventListener() {}, gatt: { connect: async () => ({ getPrimaryService: async () => service }) } };
  return {
    bluetooth: { requestDevice: async () => device },
    notify: (uuid, bytes) => listeners.get(uuid)({ target: { value: dataView(bytes) } }),
  };
}

// Browser globals the page scripts touch that need no state
const BROWSER_STUBS = {
  location: { search: '', origin: 'http://tablet', pathname: '/', protocol: 'http:', href: '' },
  localStorage: { getItem: () => null, setItem() {} },
  history: { replaceState() {} },
  screen: {},
  isSecureContext: true,
  devicePixelRatio: 1,
  fetch: async () => ({}),
  addEventListener() {},
  setInterval: () => 0,
  clearInterval() {},
  setTimeout: () => 0,
  performance,
  URLSearchParams,
};

// Elements are created on first use, so a test reads what the page wrote to them
function pageContext(bluetooth) {
  const elements = new Map();
  const getElementById = (id) => {
    if (!elements.has(id)) elements.set(id, fakeElement());
    return elements.get(id);
  };
  const context = vm.createContext({
    ...BROWSER_STUBS,
    document: { getElementById, createElement: fakeElement, addEventListener() {} },
    navigator: { bluetooth, userAgent: 'test', language: 'pl', sendBeacon: () => true },
  });
  context.window = context;
  return { context, getElementById };
}

function loadPage(page) {
  const treadmill = fakeTreadmill();
  const { context, getElementById } = pageContext(treadmill.bluetooth);
  for (const script of scriptsOf(page)) vm.runInContext(script, context);
  return { context, getElementById, treadmill };
}

test('index.html shows the speed and incline of a Treadmill Data frame', async () => {
  const { context, getElementById, treadmill } = loadPage('index.html');
  await context.ftConnect();

  treadmill.notify(TREADMILL_DATA, FRAME);

  assert.equal(getElementById('ftCur').textContent, '3.0');
  assert.equal(getElementById('ftCurIncl').textContent, '1.0');
  assert.deepEqual(JSON.parse(getElementById('ftLive').textContent),
    { flags: '0x408', speed: 3, incl: 1, ramp: 0, time: 18 });
});

test('ftms-trace.html describes a Treadmill Data frame', async () => {
  const { context, getElementById, treadmill } = loadPage('ftms-trace.html');
  await context.connect();

  treadmill.notify(TREADMILL_DATA, FRAME);

  assert.equal(getElementById('live').textContent, 'v=3.00 nach=1 czas=18');
  assert.match(getElementById('log').textContent, /2ACD  \[08 04 2c 01 0a 00 00 00 12 00\] v=3\.00 nach=1 czas=18$/);
});

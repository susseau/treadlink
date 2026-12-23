// Measures the live workout view of components/web_server/web/index.html in a headless Chrome.
// Run: node --test tools/panel_layout.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { pathToFileURL } from 'node:url';
import { html } from './panel_harness.mjs';

const CHROME = process.env.CHROME_BIN || 'google-chrome';
const CHROME_TIMEOUT_MS = 60_000;

const WINDOWS = [
  { width: 1280, height: 800 },
  { width: 800, height: 1280 },
];

const STATES = ['armed', 'running', 'hr_lost', 'hr_high', 'stopped', 'finished'];

const GROUP_STEP = {
  hr_low: 138,
  hr_high: 148,
  remaining_s: 1295,
  step: 4,
  step_count: 7,
  repeat: 2,
  repeat_count: 3,
  step_remaining_s: 95,
  next_hr_low: 115,
  next_hr_high: 138,
  next_duration_s: 180,
};

const NO_NEXT_STEP = { next_hr_low: null, next_hr_high: null, next_duration_s: null };

const VIEWS = [
  {
    name: 'krok w grupie',
    workout: GROUP_STEP,
    hr: 142,
    speedKmh: 8.5,
    texts: ['Krok 4/7 · powt. 2/3', '1:35', 'Dalej: 115–138 · 3:00'],
  },
  {
    name: 'krok poza grupą',
    workout: { ...GROUP_STEP, step: 1, repeat: null, repeat_count: null },
    hr: 142,
    speedKmh: 8.5,
    texts: ['Krok 1/7', '1:35', 'Dalej: 115–138 · 3:00'],
  },
  {
    name: 'ostatni krok',
    workout: { ...GROUP_STEP, step: 7, repeat: 3, ...NO_NEXT_STEP },
    hr: 142,
    speedKmh: 8.5,
    texts: ['Krok 7/7 · powt. 3/3', '1:35', 'Dalej: koniec'],
  },
  {
    name: 'najdłuższe teksty',
    workout: {
      ...GROUP_STEP,
      remaining_s: 7200,
      step: 64,
      step_count: 64,
      repeat: 64,
      repeat_count: 64,
      step_remaining_s: 7200,
      next_duration_s: 7200,
    },
    hr: 188,
    speedKmh: 16,
    texts: ['Krok 64/64 · powt. 64/64', '120:00', 'Dalej: 115–138 · 120:00'],
  },
];

const CASES = WINDOWS.flatMap((size) => STATES.flatMap((state) => VIEWS.map((view) => ({
  name: `${size.width}×${size.height}, ${state}, ${view.name}`,
  size,
  workout: { ...view.workout, state },
  hr: view.hr,
  speedKmh: view.speedKmh,
  texts: view.texts,
}))));

test('widok mieści się między 20% a 80% okna', () => {
  const measurements = measureInChrome(CASES);
  assert.equal(measurements.length, CASES.length);
  CASES.forEach((testCase, index) => assertFitsBand(testCase, measurements[index]));
});

function assertFitsBand({ name, size, texts }, elements) {
  assert.ok(elements.length > 0, `${name}: no visible element measured`);
  for (const text of texts) {
    assert.ok(elements.some((element) => element.text === text), `${name}: "${text}" is not visible`);
  }
  for (const { label, text, top, bottom } of elements) {
    const position = `${name}: ${label} "${text}" at ${top}–${bottom} px`;
    assert.ok(top >= size.height * 0.2, `${position} starts above 20% of the window`);
    assert.ok(bottom <= size.height * 0.8, `${position} ends below 80% of the window`);
  }
}

// Returns one list of visible elements per case
function measureInChrome(cases) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'panel-layout-'));
  try {
    const page = path.join(directory, 'page.html');
    fs.writeFileSync(page, measuringPage(cases));
    return readMeasurements(dumpDom(page, path.join(directory, 'profile')));
  } finally {
    // Chrome's helper processes can still write to the profile for a moment after it exits
    fs.rmSync(directory, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
}

function dumpDom(page, userDataDir) {
  const chrome = spawnSync(CHROME, [
    '--headless',
    '--no-sandbox',
    '--disable-gpu',
    '--virtual-time-budget=3000',
    '--dump-dom',
    `--user-data-dir=${userDataDir}`,
    pathToFileURL(page).href,
  ], { encoding: 'utf8', timeout: CHROME_TIMEOUT_MS, killSignal: 'SIGKILL' });
  if (chrome.error) {
    throw new Error(`${CHROME} failed, set CHROME_BIN to a Chrome program: ${chrome.error.message}`);
  }
  assert.equal(chrome.status, 0, `${CHROME} exited with ${chrome.status}: ${chrome.stderr}`);
  return chrome.stdout;
}

function readMeasurements(dom) {
  const result = dom.match(/<script type="application\/json" id="measurements">([^<]+)<\/script>/);
  assert.ok(result, 'Chrome returned no measurements');
  return JSON.parse(result[1]);
}

// Each window size is an iframe, so vh counts from the iframe and not from Chrome's own window
function measuringPage(cases) {
  const input = { panel: panelWithoutNetwork(), windows: WINDOWS, cases };
  return `<!DOCTYPE html>
<meta charset="UTF-8">
<script type="application/json" id="measurements"></script>
<script>(${measureCases})(${jsonForScript(input)});</script>`;
}

// The first poll would otherwise change the measured view
function panelWithoutNetwork() {
  return html.replace('<script>', '<script>\nwindow.fetch = () => new Promise(() => {});');
}

function jsonForScript(value) {
  return JSON.stringify(value).replaceAll('<', '\\u003c');
}

// Runs in the page, so it can use only its argument and the browser
async function measureCases({ panel, windows, cases }) {
  const frames = await Promise.all(windows.map(loadFrame));
  const measurements = cases.map(({ size, workout, hr, speedKmh }) => {
    const frame = frames[windows.findIndex(({ width }) => width === size.width)];
    frame.contentWindow.renderWorkout(workout, hr, speedKmh);
    return measureVisible(frame.contentDocument);
  });
  document.getElementById('measurements').textContent =
    JSON.stringify(measurements).replaceAll('<', '\\u003c');

  function loadFrame({ width, height }) {
    return new Promise((resolve) => {
      const frame = document.createElement('iframe');
      frame.style.cssText = `width:${width}px;height:${height}px;border:0`;
      frame.onload = () => resolve(frame);
      frame.srcdoc = panel;
      document.documentElement.appendChild(frame);
    });
  }

  function measureVisible(panelDocument) {
    return [...panelDocument.querySelectorAll('#workout-live *')]
      .filter((element) => element.tagName === 'BUTTON' || hasOwnText(element))
      .filter((element) => element.checkVisibility({ visibilityProperty: true }))
      .map((element) => {
        const { top, bottom } = element.getBoundingClientRect();
        const label = element.id || element.className || element.tagName;
        return { label, text: element.textContent.trim(), top, bottom };
      });
  }

  function hasOwnText(element) {
    return [...element.childNodes]
      .some((node) => node.nodeType === Node.TEXT_NODE && node.data.trim() !== '');
  }
}

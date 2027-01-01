// Opens the tablet page from components/web_server/web/tablet in a headless Chrome with a substituted
// device API, Garmin service, clock, tab visibility and full screen, and runs a test scenario on it.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { once } from 'node:events';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { dumpDom } from './headless_chrome.mjs';
import { withMobilePage } from './mobile_chrome.mjs';
import {
  createEndpoints,
  delayedAnswer,
  findEndpoint,
  nextLoad,
  playScenario,
  publishRequests,
  recordErrors,
  scenarioInterface,
  scenarioResult,
  settleWith,
  substituteClock,
  substituteFetch,
  substituteFullScreen,
  substituteVisibility,
  todayWorkoutUrls,
  wait,
} from './tablet_harness_page.mjs';

// Helpers for pageSetup. findButton and readButtons need visibleInMain and shownText, visibleInMain needs
// isVisible, and the installer installButtonControls needs findButton and boxOf.
export {
  boxOf,
  findButton,
  installButtonControls,
  isVisible,
  readButtons,
  shownText,
  visibleInMain,
} from './tablet_harness_page.mjs';

const TOOLS_DIR = fileURLToPath(new URL('.', import.meta.url));
const WEB_DIR = fileURLToPath(new URL('../components/web_server/web', import.meta.url));
const TABLET_DIR = path.join(WEB_DIR, 'tablet');
const VIRTUAL_TIME_MS = 30_000;

const DEFAULT_REPLIES = {
  stopReplies: [{}],
  configReplies: [
    { garmin_url: 'http://garmin.test', hr_max_bpm: 175, speed_max_kmh: 11, treadmill_addr: '' },
  ],
  todayReplies: [{}],
  startReplies: [{}],
  scanReplies: [{}],
  scanResultsReplies: [[]],
  connectReplies: [{}],
  planReplies: ['error'],
  traceReplies: ['error'],
};

const BUNDLE_PROGRAM = `
import sys
sys.path.insert(0, sys.argv[1])
from panel_bundle import bundle_scripts
sys.stdout.buffer.write(bundle_scripts(sys.argv[2]).encode("utf-8"))
`;

const tabletScript = execFileSync('python3', ['-c', BUNDLE_PROGRAM, TOOLS_DIR, TABLET_DIR], {
  encoding: 'utf8',
});

// Runs runScenario(page) in the browser and returns its result, which must fit in JSON.
// replies are the next answers of /api/status and the last one repeats: a status object, 'error',
// 'offline', 'not-json', 'hang', a refusal(), { text: '…' } for a body that is not JSON, or late() with any
// of them. The same go for /api/workout/stop in stopReplies, /api/config in configReplies,
// /api/workout/start in startReplies, /api/scan in scanReplies, /api/scan/results in scanResultsReplies,
// /api/connect in connectReplies, /api/workout/plan in planReplies, /api/workout/trace in traceReplies and
// /api/workout/today of the Garmin service in todayReplies. beforeLoad runs in the page before its scripts,
// on every load. windowSize is the size at the start, without the bars of the browser. fullScreen is the
// answer to a request for it: 'allowed', 'rejected' or 'unavailable'.
export async function withTabletPage(
  {
    beforeLoad = () => {},
    missingFiles = [],
    prefersDark = false,
    windowSize = { width: 1024, height: 640 },
    fullScreen = 'allowed',
    ...replies
  },
  runScenario,
) {
  const files = servedFiles({
    ...DEFAULT_REPLIES, ...replies, beforeLoad, windowSize, fullScreen, runScenario,
  });
  missingFiles.forEach((file) => files.delete(`/${file}`));
  return withServer(files, async (address, userDataDir) => {
    const options = { virtualTimeMs: VIRTUAL_TIME_MS, prefersDark };
    return readResult(await dumpDom(`${address}/scenario`, userDataDir, options));
  });
}

// Runs runSteps(page) of mobile_chrome.mjs on the tablet page with the same reply to each status request.
// Only here can the window change its size: the page learns the new one with a drawn frame, which the
// virtual time of withTabletPage can skip.
export function withMobileTabletPage({ status, windowSize, beforeLoad = () => {} }, runSteps) {
  const files = servedFiles({
    ...DEFAULT_REPLIES, replies: [status], beforeLoad, windowSize, fullScreen: 'allowed',
  });
  return withServer(files, (address, userDataDir) =>
    withMobilePage({ url: `${address}/tablet`, userDataDir, windowSize }, runSteps));
}

// For a window that holds the whole page in its designed size
export async function resizeToFullScale(page, windowSize) {
  await page.resize(windowSize);
  await page.waitUntil(() => document.getElementById('app').style.transform === 'scale(1)');
}

// For a window smaller than the designed page
export async function resizeToReducedScale(page, windowSize) {
  await page.resize(windowSize);
  await page.waitUntil(() => document.getElementById('app').style.transform !== 'scale(1)');
}

async function withServer(files, usePage) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'tablet-page-'));
  const server = await startServer(files);
  try {
    return await usePage(`http://127.0.0.1:${server.address().port}`, path.join(directory, 'profile'));
  } finally {
    server.closeAllConnections();
    server.close();
    // Chrome's helper processes can still write to the profile for a moment after it exits
    fs.rmSync(directory, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
}

// An answer with a 4xx or 5xx status and a JSON body, for any list of replies
export function refusal(status, body) {
  return { refusal: { status, body } };
}

// The given answer after delayMs instead of the usual 20 ms, for any list of replies
export function late(reply, delayMs) {
  return { late: { reply, delayMs } };
}

// Builds beforeLoad, which goes into the page as source code, so its functions are joined as text.
// The installers run in the given order and can call the helpers by name.
export function pageSetup(helpers, installers) {
  const calls = installers.map((install) => `(${install})();`);
  return `() => { ${[...helpers, ...calls].join('\n')} }`;
}

// Compares only the expected sides, to within 1 px
export function assertBox(box, expected, label) {
  for (const [side, value] of Object.entries(expected)) {
    const isClose = Math.abs(box[side] - value) <= 1;
    assert.ok(isClose, `${label}: ${side} is ${box[side]} px instead of ${value} px`);
  }
}

// screen.buttons come from readButtons
export function assertButton(screen, expected) {
  const button = screen.buttons.find(({ label }) => label === expected.label);
  assert.deepEqual(button, expected, `buttons: ${JSON.stringify(screen.buttons)}`);
}

function servedFiles({ windowSize, runScenario, ...pageOptions }) {
  return new Map([
    ['/scenario', { type: 'text/html', content: scenarioPage(windowSize, runScenario) }],
    ['/tablet', { type: 'text/html', content: tabletPage(pageOptions) }],
    ['/tablet.js', { type: 'text/javascript', content: tabletScript }],
    ['/favicon.svg', { type: 'image/svg+xml', content: readFile(WEB_DIR, 'favicon.svg') }],
    ...styleFiles(),
    ...fontFiles(),
  ]);
}

function styleFiles() {
  return fs.readdirSync(TABLET_DIR).filter((name) => name.endsWith('.css')).map((name) =>
    [`/${name}`, { type: 'text/css', content: readFile(TABLET_DIR, name) }]);
}

function fontFiles() {
  const directory = path.join(TABLET_DIR, 'fonts');
  return fs.readdirSync(directory).map((name) =>
    [`/fonts/${name}`, { type: 'font/woff2', content: fs.readFileSync(path.join(directory, name)) }]);
}

function readFile(directory, name) {
  return fs.readFileSync(path.join(directory, name), 'utf8');
}

async function startServer(files) {
  const server = http.createServer((request, response) => {
    const file = files.get(request.url);
    if (!file) {
      response.writeHead(404).end();
      return;
    }
    response.writeHead(200, { 'Content-Type': `${file.type}; charset=utf-8` }).end(file.content);
  });
  server.listen(0, '127.0.0.1');
  await once(server, 'listening');
  return server;
}

function readResult(dom) {
  const match = dom.match(/<script type="application\/json" id="result">([^<]+)<\/script>/);
  if (!match) throw new Error(`The scenario did not finish within ${VIRTUAL_TIME_MS} ms of page time`);
  const result = JSON.parse(match[1]);
  if (result.error !== undefined) throw new Error(`The scenario failed in the page: ${result.error}`);
  // JSON.stringify leaves out undefined and functions
  if (!('value' in result)) throw new Error('The scenario returned no value that fits in JSON');
  return result.value;
}

function tabletPage({ beforeLoad, fullScreen, ...replies }) {
  const page = readFile(TABLET_DIR, 'tablet.html');
  if (!page.includes('<head>')) throw new Error('tablet.html has no <head> for the test script');
  const input = JSON.stringify(replies).replaceAll('<', '\\u003c');
  const substitutes = [
    substituteFetch,
    createEndpoints,
    todayWorkoutUrls,
    publishRequests,
    findEndpoint,
    delayedAnswer,
    settleWith,
    substituteClock,
    substituteVisibility,
    substituteFullScreen,
    recordErrors,
  ];
  // The outer function keeps these names out of the global scope that the page's scripts share
  const script = `<script>(() => {
${substitutes.join('\n')}
window.harness = {};
substituteFetch(${input});
substituteClock();
substituteVisibility();
substituteFullScreen('${fullScreen}');
recordErrors();
})();
(${beforeLoad})();</script>`;
  return page.replace('<head>', () => `<head>${script}`);
}

function scenarioPage({ width, height }, runScenario) {
  return `<!DOCTYPE html>
<meta charset="UTF-8">
<iframe src="/tablet" style="width:${width}px;height:${height}px;border:0"></iframe>
<script type="application/json" id="result"></script>
<script>${[playScenario, scenarioResult, scenarioInterface, nextLoad, wait].join('\n')}
playScenario(${runScenario});</script>`;
}

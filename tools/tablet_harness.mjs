// Opens the tablet page from components/web_server/web/tablet in a headless Chrome with a substituted
// /api/status, /api/workout/stop, clock, tab visibility and full screen, and runs a test scenario on it.
import { execFileSync } from 'node:child_process';
import { once } from 'node:events';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { dumpDom } from './headless_chrome.mjs';
import { withMobilePage } from './mobile_chrome.mjs';

const TOOLS_DIR = fileURLToPath(new URL('.', import.meta.url));
const WEB_DIR = fileURLToPath(new URL('../components/web_server/web', import.meta.url));
const TABLET_DIR = path.join(WEB_DIR, 'tablet');
const VIRTUAL_TIME_MS = 30_000;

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
// 'offline', 'not-json' or 'hang'. stopReplies are the same for /api/workout/stop. beforeLoad runs in
// the page before its scripts, on every load. windowSize is the size at the start, without the bars of
// the browser. fullScreen is the answer to a request for it: 'allowed', 'rejected' or 'unavailable'.
export async function withTabletPage(
  {
    replies,
    stopReplies = [{}],
    beforeLoad = () => {},
    missingFiles = [],
    prefersDark = false,
    windowSize = { width: 1024, height: 640 },
    fullScreen = 'allowed',
  },
  runScenario,
) {
  const files = servedFiles({ replies, stopReplies, beforeLoad, windowSize, fullScreen, runScenario });
  missingFiles.forEach((file) => files.delete(`/${file}`));
  return withServer(files, async (address, userDataDir) => {
    const options = { virtualTimeMs: VIRTUAL_TIME_MS, prefersDark };
    return readResult(await dumpDom(`${address}/scenario`, userDataDir, options));
  });
}

// Runs runSteps(page) of mobile_chrome.mjs on the tablet page with the same reply to each status request
export function withMobileTabletPage({ status, windowSize }, runSteps) {
  const files = servedFiles({
    replies: [status], stopReplies: [{}], beforeLoad: () => {}, windowSize, fullScreen: 'allowed',
  });
  return withServer(files, (address, userDataDir) =>
    withMobilePage({ url: `${address}/tablet`, userDataDir, windowSize }, runSteps));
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

// Builds beforeLoad, which goes into the page as source code, so its functions are joined as text.
// The installers run in the given order and can call the helpers by name.
export function pageSetup(helpers, installers) {
  const calls = installers.map((install) => `(${install})();`);
  return `() => { ${[...helpers, ...calls].join('\n')} }`;
}

function servedFiles({ windowSize, runScenario, ...pageOptions }) {
  return new Map([
    ['/scenario', { type: 'text/html', content: scenarioPage(windowSize, runScenario) }],
    ['/tablet', { type: 'text/html', content: tabletPage(pageOptions) }],
    ['/theme.css', { type: 'text/css', content: readFile(TABLET_DIR, 'theme.css') }],
    ['/tablet.css', { type: 'text/css', content: readFile(TABLET_DIR, 'tablet.css') }],
    ['/tablet.js', { type: 'text/javascript', content: tabletScript }],
    ['/favicon.svg', { type: 'image/svg+xml', content: readFile(WEB_DIR, 'favicon.svg') }],
    ...fontFiles(),
  ]);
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

function tabletPage({ replies, stopReplies, beforeLoad, fullScreen }) {
  const page = readFile(TABLET_DIR, 'tablet.html');
  if (!page.includes('<head>')) throw new Error('tablet.html has no <head> for the test script');
  const input = JSON.stringify({ replies, stopReplies }).replaceAll('<', '\\u003c');
  const substitutes = [
    substituteFetch,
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

// The functions from here to recordErrors run in the tablet page before its scripts, so they can use
// only each other, their arguments and the browser. Each adds its part to window.harness.

// fetch is replaced here and not on the server, because Chrome's virtual time stops during a request
function substituteFetch({ replies, stopReplies }) {
  const REPLY_DELAY_MS = 20;
  // performance.now() is off by a random 0.1 ms, so a pause of exactly 1000 ms could read as 999.9.
  // The browser's own Date also keeps running when a scenario stops the page's clock.
  const BrowserDate = Date;
  const endpoints = {
    'GET /api/status': { replies, requests: [] },
    'POST /api/workout/stop': { replies: stopReplies, requests: [] },
  };
  window.harness.requests = endpoints['GET /api/status'].requests;
  window.harness.stopRequests = endpoints['POST /api/workout/stop'].requests;

  window.fetch = (url, { method = 'GET', signal } = {}) => {
    const endpoint = endpoints[`${method} ${new URL(url, location.href).pathname}`];
    if (!endpoint) throw new Error(`The test has no answer for ${method} ${url}`);

    const { requests } = endpoint;
    const reply = endpoint.replies[Math.min(requests.length, endpoint.replies.length - 1)];
    const request = { startedAt: BrowserDate.now() };
    requests.push(request);
    return new Promise((resolve, reject) => {
      const answer = setTimeout(() => {
        if (reply === 'hang') return;
        request.endedAt = BrowserDate.now();
        settleWith(reply, resolve, reject);
      }, REPLY_DELAY_MS);
      signal?.addEventListener('abort', () => {
        if (request.endedAt !== undefined) return;
        clearTimeout(answer);
        request.endedAt = BrowserDate.now();
        reject(signal.reason);
      });
    });
  };
}

function settleWith(reply, resolve, reject) {
  if (reply === 'offline') reject(new TypeError('Failed to fetch'));
  else if (reply === 'error') resolve(new Response('', { status: 500 }));
  else if (reply === 'not-json') resolve(new Response('<html>'));
  else resolve(Response.json(reply));
}

function substituteClock() {
  const BrowserDate = Date;
  let stoppedTime;

  window.Date = class extends BrowserDate {
    constructor(...values) {
      super(...(values.length === 0 ? [window.Date.now()] : values));
    }

    static now() {
      return stoppedTime ?? BrowserDate.now();
    }
  };
  window.harness.setClock = (time) => {
    const [hours, minutes] = time.split(':').map(Number);
    stoppedTime = new BrowserDate().setHours(hours, minutes, 0, 0);
  };
}

function substituteVisibility() {
  let isHidden = false;

  Object.defineProperty(document, 'hidden', { get: () => isHidden });
  Object.defineProperty(document, 'visibilityState', { get: () => (isHidden ? 'hidden' : 'visible') });
  window.harness.setHidden = (hidden) => {
    isHidden = hidden;
    document.dispatchEvent(new Event('visibilitychange'));
  };
}

// The browser gives the full screen only after a real touch, which a scenario cannot make
function substituteFullScreen(answer) {
  let fullScreenElement = null;

  Object.defineProperty(document, 'fullscreenEnabled', { get: () => answer !== 'unavailable' });
  Object.defineProperty(document, 'fullscreenElement', { get: () => fullScreenElement });
  Element.prototype.requestFullscreen = async function requestFullscreen() {
    if (answer !== 'allowed') throw new TypeError('The test rejects the full screen');
    changeTo(this);
  };
  document.exitFullscreen = async () => changeTo(null);
  window.harness.leaveFullScreen = () => changeTo(null);

  function changeTo(element) {
    fullScreenElement = element;
    document.dispatchEvent(new Event('fullscreenchange'));
  }
}

function recordErrors() {
  const errors = [];
  window.harness.errors = errors;
  console.error = (...values) => errors.push(values.map(String).join(' '));
}

// The functions from here on run in the page around the tablet page, so they can use only each other,
// their arguments and the browser

async function playScenario(runScenario) {
  const frame = document.querySelector('iframe');
  await nextLoad(frame);
  const result = await scenarioResult(runScenario, scenarioInterface(frame));
  document.getElementById('result').textContent = result.replaceAll('<', '\\u003c');
  // Chrome would otherwise keep the page polling until the virtual time runs out
  frame.remove();
}

// Returns JSON, so that a result that does not fit in JSON is reported like any other scenario error
async function scenarioResult(runScenario, page) {
  try {
    return JSON.stringify({ value: await runScenario(page) });
  } catch (error) {
    return JSON.stringify({ error: String(error?.stack ?? error) });
  }
}

function scenarioInterface(frame) {
  // Longer than drawing a reply takes, shorter than the pause before the next request
  const DRAWING_MS = 100;
  return {
    get window() { return frame.contentWindow; },
    get requests() { return frame.contentWindow.harness.requests; },
    get stopRequests() { return frame.contentWindow.harness.stopRequests; },
    get errors() { return frame.contentWindow.harness.errors; },
    setClock: (time) => frame.contentWindow.harness.setClock(time),
    setHidden: (hidden) => frame.contentWindow.harness.setHidden(hidden),
    leaveFullScreen: () => frame.contentWindow.harness.leaveFullScreen(),
    wait,
    resize(width, height) {
      frame.style.width = `${width}px`;
      frame.style.height = `${height}px`;
      // The browser sends it with the next drawn frame, which Chrome's virtual time can skip
      frame.contentWindow.dispatchEvent(new Event('resize'));
    },
    async reply(number) {
      while (frame.contentWindow.harness.requests[number - 1]?.endedAt === undefined) await wait(10);
      await wait(DRAWING_MS);
    },
    async reload() {
      const loaded = nextLoad(frame);
      frame.contentWindow.location.reload();
      await loaded;
    },
  };
}

function nextLoad(frame) {
  return new Promise((resolve) => frame.addEventListener('load', resolve, { once: true }));
}

function wait(milliseconds) {
  return new Promise((resolve) => setTimeout(resolve, milliseconds));
}

// Opens the tablet page from components/web_server/web/tablet in a headless Chrome with a substituted
// /api/status, clock and tab visibility, and runs a test scenario on it.
import { execFileSync } from 'node:child_process';
import { once } from 'node:events';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { dumpDom } from './headless_chrome.mjs';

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
// 'offline', 'not-json' or 'hang'. beforeLoad runs in the page before its scripts, on every load.
export async function withTabletPage(
  { replies, beforeLoad = () => {}, missingFiles = [], prefersDark = false },
  runScenario,
) {
  const files = servedFiles({ replies, beforeLoad, runScenario });
  missingFiles.forEach((file) => files.delete(`/${file}`));
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'tablet-page-'));
  const server = await startServer(files);
  try {
    const url = `http://127.0.0.1:${server.address().port}/scenario`;
    const options = { virtualTimeMs: VIRTUAL_TIME_MS, prefersDark };
    return readResult(await dumpDom(url, path.join(directory, 'profile'), options));
  } finally {
    server.closeAllConnections();
    server.close();
    // Chrome's helper processes can still write to the profile for a moment after it exits
    fs.rmSync(directory, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
}

function servedFiles({ replies, beforeLoad, runScenario }) {
  return new Map([
    ['/scenario', { type: 'text/html', content: scenarioPage(runScenario) }],
    ['/tablet', { type: 'text/html', content: tabletPage(replies, beforeLoad) }],
    ['/theme.css', { type: 'text/css', content: readFile(TABLET_DIR, 'theme.css') }],
    ['/tablet.css', { type: 'text/css', content: readFile(TABLET_DIR, 'tablet.css') }],
    ['/tablet.js', { type: 'text/javascript', content: tabletScript }],
    ['/favicon.svg', { type: 'image/svg+xml', content: readFile(WEB_DIR, 'favicon.svg') }],
  ]);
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
  const { value, error } = JSON.parse(match[1]);
  if (error) throw new Error(`The scenario failed in the page: ${error}`);
  return value;
}

function tabletPage(replies, beforeLoad) {
  const page = readFile(TABLET_DIR, 'tablet.html');
  if (!page.includes('<head>')) throw new Error('tablet.html has no <head> for the test script');
  const input = JSON.stringify(replies).replaceAll('<', '\\u003c');
  const script = `<script>(${substituteBrowser})(${input});\n(${beforeLoad})();</script>`;
  return page.replace('<head>', () => `<head>${script}`);
}

function scenarioPage(runScenario) {
  return `<!DOCTYPE html>
<meta charset="UTF-8">
<iframe src="/tablet" style="width:1024px;height:640px;border:0"></iframe>
<script type="application/json" id="result"></script>
<script>(${playScenario})(${runScenario});</script>`;
}

// Runs in the tablet page before its scripts, so it can use only its argument and the browser.
// fetch is replaced here and not on the server, because Chrome's virtual time stops during a request.
function substituteBrowser(replies) {
  const REPLY_DELAY_MS = 20;
  const BrowserDate = Date;
  const requests = [];
  const errors = [];
  let isHidden = false;
  let stoppedTime;

  window.harness = { requests, errors, setClock, setHidden };
  window.fetch = answerStatus;
  window.Date = class extends BrowserDate {
    constructor(...values) {
      super(...(values.length === 0 ? [window.Date.now()] : values));
    }

    static now() {
      return stoppedTime ?? BrowserDate.now();
    }
  };
  console.error = (...values) => errors.push(values.map(String).join(' '));
  Object.defineProperty(document, 'hidden', { get: () => isHidden });
  Object.defineProperty(document, 'visibilityState', { get: () => (isHidden ? 'hidden' : 'visible') });

  function setClock(time) {
    const [hours, minutes] = time.split(':').map(Number);
    stoppedTime = new BrowserDate().setHours(hours, minutes, 0, 0);
  }

  function setHidden(hidden) {
    isHidden = hidden;
    document.dispatchEvent(new Event('visibilitychange'));
  }

  // performance.now() is off by a random 0.1 ms, so a pause of exactly 1000 ms could read as 999.9
  function millisecondsNow() {
    return BrowserDate.now();
  }

  function answerStatus(url, { signal } = {}) {
    if (new URL(url, location.href).pathname !== '/api/status') {
      throw new Error(`The test has no answer for ${url}`);
    }
    const reply = replies[Math.min(requests.length, replies.length - 1)];
    const request = { startedAt: millisecondsNow() };
    requests.push(request);
    return new Promise((resolve, reject) => {
      const end = (settle) => {
        request.endedAt = millisecondsNow();
        settle();
      };
      const answer = setTimeout(() => {
        if (reply !== 'hang') end(() => settleWith(reply, resolve, reject));
      }, REPLY_DELAY_MS);
      signal?.addEventListener('abort', () => {
        if (request.endedAt !== undefined) return;
        clearTimeout(answer);
        end(() => reject(signal.reason));
      });
    });
  }

  function settleWith(reply, resolve, reject) {
    if (reply === 'offline') reject(new TypeError('Failed to fetch'));
    else if (reply === 'error') resolve(new Response('', { status: 500 }));
    else if (reply === 'not-json') resolve(new Response('<html>'));
    else resolve(Response.json(reply));
  }
}

// Runs in the page around the tablet page, so it can use only its argument and the browser
async function playScenario(runScenario) {
  // Longer than drawing a reply takes, shorter than the pause before the next request
  const DRAWING_MS = 100;
  const frame = document.querySelector('iframe');
  const page = {
    get window() { return frame.contentWindow; },
    get requests() { return frame.contentWindow.harness.requests; },
    get errors() { return frame.contentWindow.harness.errors; },
    setClock: (time) => frame.contentWindow.harness.setClock(time),
    setHidden: (hidden) => frame.contentWindow.harness.setHidden(hidden),
    wait,
    async reply(number) {
      while (page.requests[number - 1]?.endedAt === undefined) await wait(10);
      await wait(DRAWING_MS);
    },
    async reload() {
      const loaded = nextLoad();
      frame.contentWindow.location.reload();
      await loaded;
    },
  };

  await nextLoad();
  const result = await runScenario(page).then((value) => ({ value }), (error) => ({ error: error.stack }));
  document.getElementById('result').textContent = JSON.stringify(result).replaceAll('<', '\\u003c');
  // Chrome would otherwise keep the page polling until the virtual time runs out
  frame.remove();

  function wait(milliseconds) {
    return new Promise((resolve) => setTimeout(resolve, milliseconds));
  }

  function nextLoad() {
    return new Promise((resolve) => frame.addEventListener('load', resolve, { once: true }));
  }
}

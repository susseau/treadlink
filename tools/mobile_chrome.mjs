// Runs a page in a headless Chrome that acts like the one on a tablet: it obeys the viewport tag, zooms
// by itself and takes touches (CHROME_BIN replaces google-chrome). Unlike in headless_chrome.mjs, the
// time is real.
import { spawn } from 'node:child_process';
import { CHROME, HEADLESS_ARGUMENTS } from './headless_chrome.mjs';

const ANSWER_TIMEOUT_MS = 30_000;
const POLL_MS = 50;

// Opens url in a window of windowSize and returns the result of runSteps(page)
export async function withMobilePage({ url, userDataDir, windowSize }, runSteps) {
  const chrome = startChrome(userDataDir);
  try {
    const page = pageInterface(await attachToNewPage(chrome.send));
    await page.allowTouch();
    await page.resize(windowSize);
    await page.open(url);
    return await runSteps(page);
  } finally {
    await chrome.stop();
  }
}

// Returns send(method, params, sessionId), which gives the result of a DevTools command, and stop()
function startChrome(userDataDir) {
  const chrome = spawn(
    CHROME,
    [...HEADLESS_ARGUMENTS, '--remote-debugging-pipe', `--user-data-dir=${userDataDir}`],
    // Chrome reads commands from the descriptor 3 and writes answers to 4
    { stdio: ['ignore', 'ignore', 'pipe', 'pipe', 'pipe'] },
  );
  const [commandPipe, answerPipe] = chrome.stdio.slice(3);
  const waiting = new Map();
  let lastId = 0;
  let endError;
  settleAnswers(answerPipe, waiting);
  // Writing to a Chrome that is gone fails too, but only its end says why
  commandPipe.on('error', () => {});
  const ended = endOf(chrome).then((error) => {
    endError = error;
    waiting.forEach((command) => command.reject(error));
  });

  return {
    async send(method, params = {}, sessionId = undefined) {
      if (endError) throw endError;
      lastId += 1;
      const id = lastId;
      const answer = answerTo(id, method, waiting);
      commandPipe.write(`${JSON.stringify({ id, method, params, sessionId })}\0`);
      return answer;
    },
    async stop() {
      chrome.kill('SIGKILL');
      // A Chrome started by a script in CHROME_BIN outlives it and would hold the pipes open
      chrome.stdio.forEach((pipe) => pipe?.destroy());
      await ended;
    },
  };
}

// Resolves with an error that says why Chrome did not start or why it ended
function endOf(chrome) {
  let errorOutput = '';
  chrome.stderr.setEncoding('utf8').on('data', (chunk) => { errorOutput += chunk; });
  return new Promise((resolve) => {
    chrome.on('error', (error) => resolve(
      new Error(`${CHROME} failed, set CHROME_BIN to a Chrome program: ${error.message}`, { cause: error }),
    ));
    chrome.on('close', (code, signal) => resolve(
      new Error(`${CHROME} exited with ${code ?? signal}: ${errorOutput}`),
    ));
  });
}

function answerTo(id, method, waiting) {
  return new Promise((resolve, reject) => {
    const settleWith = (finish) => (value) => {
      clearTimeout(timeout);
      waiting.delete(id);
      finish(value);
    };
    const command = { method, resolve: settleWith(resolve), reject: settleWith(reject) };
    const timeout = setTimeout(
      () => command.reject(new Error(`${CHROME} did not answer ${method} within ${ANSWER_TIMEOUT_MS} ms`)),
      ANSWER_TIMEOUT_MS,
    );
    waiting.set(id, command);
  });
}

// Chrome ends each message with a zero byte; the ones without a waiting id are events
function settleAnswers(answerPipe, waiting) {
  let received = '';
  answerPipe.setEncoding('utf8').on('data', (chunk) => {
    const messages = (received + chunk).split('\0');
    received = messages.pop();
    messages.map((message) => JSON.parse(message)).forEach(({ id, error, result }) => {
      const command = waiting.get(id);
      if (error) command?.reject(new Error(`${command.method}: ${error.message}`));
      else command?.resolve(result);
    });
  });
}

// Returns send(method, params) for a new page
async function attachToNewPage(send) {
  const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  return (method, params) => send(method, params, sessionId);
}

function pageInterface(send) {
  return {
    open: (url) => send('Page.navigate', { url }),
    allowTouch: () => send('Emulation.setTouchEmulationEnabled', { enabled: true }),
    resize: ({ width, height }) => send(
      'Emulation.setDeviceMetricsOverride',
      { width, height, deviceScaleFactor: 1, mobile: true },
    ),
    // Input.synthesizeTapGesture sends touches too, but the page gets no click from them
    async tap(x, y) {
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] });
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    },
    read: (read) => readInPage(send, read),
    async waitUntil(isReady) {
      const deadline = Date.now() + ANSWER_TIMEOUT_MS;
      while (!(await readInPage(send, isReady))) {
        if (Date.now() > deadline) throw new Error(`Not true within ${ANSWER_TIMEOUT_MS} ms: ${isReady}`);
        await new Promise((resolve) => setTimeout(resolve, POLL_MS));
      }
    },
  };
}

// Runs read() in the page, where it can use only the browser
async function readInPage(send, read) {
  const { result, exceptionDetails } = await send(
    'Runtime.evaluate',
    { expression: `(${read})()`, returnByValue: true },
  );
  if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
  return result.value;
}

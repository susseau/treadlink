// Runs a page in a headless Chrome that acts like the one on a tablet: it obeys the viewport tag, zooms
// by itself and takes touches (CHROME_BIN replaces google-chrome). Unlike in headless_chrome.mjs, the
// time is real.
import { spawn } from 'node:child_process';
import { once } from 'node:events';

const CHROME = process.env.CHROME_BIN || 'google-chrome';
const ANSWER_TIMEOUT_MS = 30_000;
const POLL_MS = 50;

// Opens url in a window of windowSize and returns the result of runSteps(page)
export async function withMobilePage({ url, userDataDir, windowSize }, runSteps) {
  const chrome = spawn(
    CHROME,
    ['--headless', '--no-sandbox', '--disable-gpu', '--remote-debugging-pipe', `--user-data-dir=${userDataDir}`],
    // Chrome reads commands from the descriptor 3 and writes answers to 4
    { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] },
  );
  const exited = once(chrome, 'exit');
  // Reported by the first command, which gets no answer
  exited.catch(() => {});
  try {
    const page = await openMobilePage(commandSender(chrome), windowSize);
    await page.open(url);
    return await runSteps(page);
  } finally {
    if (chrome.pid !== undefined && chrome.exitCode === null) {
      chrome.kill('SIGKILL');
      await exited;
    }
  }
}

// Returns send(method, params, sessionId), which gives the result of a DevTools command
function commandSender(chrome) {
  const waiting = new Map();
  let lastId = 0;
  let received = '';
  chrome.stdio[4].setEncoding('utf8').on('data', (chunk) => {
    const messages = (received + chunk).split('\0');
    received = messages.pop();
    messages.map((message) => JSON.parse(message)).forEach(({ id, error, result }) => {
      const command = waiting.get(id);
      if (!command) return;
      waiting.delete(id);
      if (error) command.reject(new Error(`${command.method}: ${error.message}`));
      else command.resolve(result);
    });
  });
  // Writing to a Chrome that is gone; the command without an answer reports it
  chrome.stdio[3].on('error', () => {});

  return (method, params = {}, sessionId = undefined) => {
    lastId += 1;
    const id = lastId;
    return new Promise((resolve, reject) => {
      const timeout = setTimeout(
        () => reject(new Error(`${CHROME} did not answer ${method} within ${ANSWER_TIMEOUT_MS} ms`)),
        ANSWER_TIMEOUT_MS,
      );
      const settle = (finish) => (value) => {
        clearTimeout(timeout);
        finish(value);
      };
      waiting.set(id, { method, resolve: settle(resolve), reject: settle(reject) });
      chrome.stdio[3].write(`${JSON.stringify({ id, method, params, sessionId })}\0`);
    });
  };
}

async function openMobilePage(send, windowSize) {
  const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const sendToPage = (method, params) => send(method, params, sessionId);

  const page = {
    open: (url) => sendToPage('Page.navigate', { url }),
    resize: ({ width, height }) => sendToPage(
      'Emulation.setDeviceMetricsOverride',
      { width, height, deviceScaleFactor: 1, mobile: true },
    ),
    // Input.synthesizeTapGesture sends touches too, but the page gets no click from them
    async tap(x, y) {
      await sendToPage('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] });
      await sendToPage('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    },
    // Runs read() in the page, which can use only the browser
    async read(read) {
      const { result, exceptionDetails } = await sendToPage(
        'Runtime.evaluate',
        { expression: `(${read})()`, returnByValue: true },
      );
      if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
      return result.value;
    },
    async waitUntil(isReady) {
      const deadline = Date.now() + ANSWER_TIMEOUT_MS;
      while (!(await page.read(isReady))) {
        if (Date.now() > deadline) throw new Error(`Not true within ${ANSWER_TIMEOUT_MS} ms: ${isReady}`);
        await new Promise((resolve) => setTimeout(resolve, POLL_MS));
      }
    },
  };
  await sendToPage('Emulation.setTouchEmulationEnabled', { enabled: true });
  await page.resize(windowSize);
  return page;
}

// Browser side of tablet_harness.mjs, which puts these functions in its pages as source code: the
// substitutes for the device and the browser in the tablet page and the player of a test scenario.

// The functions from here to recordErrors run in the tablet page before its scripts, so they can use
// only each other, their arguments and the browser. Each part of the harness they make for a scenario
// goes to window.harness.

// fetch is replaced here and not on the server, because Chrome's virtual time stops during a request
export function substituteFetch(replies) {
  // performance.now() is off by a random 0.1 ms, so a pause of exactly 1000 ms could read as 999.9.
  // The browser's own Date also keeps running when a scenario stops the page's clock.
  const BrowserDate = Date;
  const endpoints = createEndpoints(replies);
  publishRequests(endpoints);

  window.fetch = (url, { method = 'GET', body, signal } = {}) => {
    const endpoint = findEndpoint(endpoints, method, url);
    if (!endpoint) throw new Error(`The test has no answer for ${method} ${url}`);

    const { requests } = endpoint;
    const reply = endpoint.replies[Math.min(requests.length, endpoint.replies.length - 1)];
    const request = { url, body, startedAt: BrowserDate.now() };
    requests.push(request);
    // The page can abort a request that already has its answer
    const recordEnd = () => { request.endedAt ??= BrowserDate.now(); };
    return delayedAnswer(reply, signal, recordEnd);
  };
}

export function createEndpoints({ replies, ...otherReplies }) {
  const { stopReplies, configReplies, todayReplies, startReplies } = otherReplies;
  const { scanReplies, scanResultsReplies, connectReplies, planReplies, traceReplies } = otherReplies;
  return {
    status: { replies, requests: [] },
    config: { replies: configReplies, requests: [] },
    start: { replies: startReplies, requests: [] },
    stop: { replies: stopReplies, requests: [] },
    today: { replies: todayReplies, requests: [], urls: todayWorkoutUrls(configReplies) },
    scan: { replies: scanReplies, requests: [] },
    scanResults: { replies: scanResultsReplies, requests: [] },
    connect: { replies: connectReplies, requests: [] },
    plan: { replies: planReplies, requests: [] },
    trace: { replies: traceReplies, requests: [] },
  };
}

// The service answers only under the addresses that the device gives in its settings
export function todayWorkoutUrls(configReplies) {
  return configReplies
    .filter((config) => config.garmin_url)
    .map((config) => `${config.garmin_url.replace(/\/+$/, '')}/api/workout/today`);
}

export function publishRequests(endpoints) {
  window.harness.requests = endpoints.status.requests;
  window.harness.configRequests = endpoints.config.requests;
  window.harness.startRequests = endpoints.start.requests;
  window.harness.stopRequests = endpoints.stop.requests;
  window.harness.todayRequests = endpoints.today.requests;
  window.harness.scanRequests = endpoints.scan.requests;
  window.harness.scanResultsRequests = endpoints.scanResults.requests;
  window.harness.connectRequests = endpoints.connect.requests;
  window.harness.planRequests = endpoints.plan.requests;
  window.harness.traceRequests = endpoints.trace.requests;
}

export function findEndpoint(endpoints, method, url) {
  const { origin, pathname } = new URL(url, location.href);
  if (origin === location.origin) {
    const deviceEndpoints = {
      'GET /api/status': endpoints.status,
      'GET /api/config': endpoints.config,
      'POST /api/workout/start': endpoints.start,
      'POST /api/workout/stop': endpoints.stop,
      'POST /api/scan': endpoints.scan,
      'GET /api/scan/results': endpoints.scanResults,
      'POST /api/connect': endpoints.connect,
      'GET /api/workout/plan': endpoints.plan,
      'GET /api/workout/trace': endpoints.trace,
    };
    return deviceEndpoints[`${method} ${pathname}`];
  }
  const isTodayWorkout = method === 'GET' && endpoints.today.urls.includes(url);
  return isTodayWorkout ? endpoints.today : undefined;
}

export function delayedAnswer(listedReply, signal, recordEnd) {
  const { reply, delayMs } = listedReply?.late ?? { reply: listedReply, delayMs: 20 };
  return new Promise((resolve, reject) => {
    const answer = setTimeout(() => {
      if (reply === 'hang') return;
      recordEnd();
      settleWith(reply, resolve, reject);
    }, delayMs);
    signal?.addEventListener('abort', () => {
      clearTimeout(answer);
      recordEnd();
      reject(signal.reason);
    });
  });
}

export function settleWith(reply, resolve, reject) {
  if (reply === 'offline') reject(new TypeError('Failed to fetch'));
  else if (reply === 'error') resolve(new Response('', { status: 500 }));
  else if (reply === 'not-json') resolve(new Response('<html>'));
  else if (reply?.text !== undefined) resolve(new Response(reply.text));
  else if (reply?.refusal) resolve(Response.json(reply.refusal.body, { status: reply.refusal.status }));
  else resolve(Response.json(reply));
}

export function substituteClock() {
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
  window.harness.setClock = (time, dayOffset = 0) => {
    const [hours, minutes] = time.split(':').map(Number);
    const date = new BrowserDate();
    date.setDate(date.getDate() + dayOffset);
    stoppedTime = date.setHours(hours, minutes, 0, 0);
  };
}

export function substituteVisibility() {
  let isHidden = false;

  Object.defineProperty(document, 'hidden', { get: () => isHidden });
  Object.defineProperty(document, 'visibilityState', { get: () => (isHidden ? 'hidden' : 'visible') });
  window.harness.setHidden = (hidden) => {
    isHidden = hidden;
    document.dispatchEvent(new Event('visibilitychange'));
  };
}

// The browser gives the full screen only after a real touch, which a scenario cannot make
export function substituteFullScreen(answer) {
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

export function recordErrors() {
  const errors = [];
  window.harness.errors = errors;
  console.error = (...values) => errors.push(values.map(String).join(' '));
}

// The functions from here on run in the page around the tablet page, so they can use only each other,
// their arguments and the browser

export async function playScenario(runScenario) {
  const frame = document.querySelector('iframe');
  await nextLoad(frame);
  const result = await scenarioResult(runScenario, scenarioInterface(frame));
  document.getElementById('result').textContent = result.replaceAll('<', '\\u003c');
  // Chrome would otherwise keep the page polling until the virtual time runs out
  frame.remove();
}

// Returns JSON, so that a result that does not fit in JSON is reported like any other scenario error
export async function scenarioResult(runScenario, page) {
  try {
    return JSON.stringify({ value: await runScenario(page) });
  } catch (error) {
    return JSON.stringify({ error: String(error?.stack ?? error) });
  }
}

export function scenarioInterface(frame) {
  // Longer than drawing a reply takes, shorter than the pause before the next request
  const DRAWING_MS = 100;
  return {
    get window() { return frame.contentWindow; },
    get requests() { return frame.contentWindow.harness.requests; },
    get configRequests() { return frame.contentWindow.harness.configRequests; },
    get todayRequests() { return frame.contentWindow.harness.todayRequests; },
    get startRequests() { return frame.contentWindow.harness.startRequests; },
    get stopRequests() { return frame.contentWindow.harness.stopRequests; },
    get scanRequests() { return frame.contentWindow.harness.scanRequests; },
    get scanResultsRequests() { return frame.contentWindow.harness.scanResultsRequests; },
    get connectRequests() { return frame.contentWindow.harness.connectRequests; },
    get planRequests() { return frame.contentWindow.harness.planRequests; },
    get traceRequests() { return frame.contentWindow.harness.traceRequests; },
    get errors() { return frame.contentWindow.harness.errors; },
    setClock: (time, dayOffset) => frame.contentWindow.harness.setClock(time, dayOffset),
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

export function nextLoad(frame) {
  return new Promise((resolve) => frame.addEventListener('load', resolve, { once: true }));
}

export function wait(milliseconds) {
  return new Promise((resolve) => setTimeout(resolve, milliseconds));
}

// The functions from here on are for the readers and controls that a test puts in the tablet page

export function findButton(label) {
  const button = visibleInMain('button').find((element) => shownText(element) === label);
  if (!button) throw new Error(`The page has no button "${label}"`);
  return button;
}

export function readButtons() {
  return visibleInMain('button')
    .map((button) => ({ label: shownText(button), isDisabled: button.disabled }));
}

// An installer for pageSetup
export function installButtonControls() {
  // A disabled button ignores click(), just as it ignores a touch
  window.tapButton = (label) => findButton(label).click();

  window.readButtonBox = (label) => boxOf(findButton(label));
}

export function visibleInMain(selector) {
  const main = document.querySelector('main');
  if (!main) throw new Error('The page has no main');
  return [...main.querySelectorAll(selector)].filter(isVisible);
}

export function isVisible(element) {
  return element.checkVisibility({ visibilityProperty: true, opacityProperty: true });
}

// Takes a Range too
export function boxOf(element) {
  const { x, y, width, height } = element.getBoundingClientRect();
  return { x, y, width, height };
}

// innerText puts line breaks between the items of a flex row
export function shownText(element) {
  return element.innerText.trim().replace(/\s+/g, ' ');
}

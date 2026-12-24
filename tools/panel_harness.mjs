// Runs the panel script of components/web_server/web/index.html on a fake DOM.
import fs from 'node:fs';
import vm from 'node:vm';

const INDEX_HTML = new URL('../components/web_server/web/index.html', import.meta.url);
const PANEL_CSS = new URL('../components/web_server/web/panel.css', import.meta.url);
const STYLESHEET_LINK = '<link rel="stylesheet" href="panel.css">';

// The page with its styles inline, so a test can open it without a server
export const html = inlineStyles(fs.readFileSync(INDEX_HTML, 'utf8'));
const script = html.match(/<script>([\s\S]*)<\/script>/)[1];

// "workout" of /api/status in step 4 of the README example: the second repetition of 138–148
export const GROUP_STEP = {
  state: 'running',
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

export const NO_NEXT_STEP = { next_hr_low: null, next_hr_high: null, next_duration_s: null };

// overrides replace fields of the script's global context, e.g. fetch or localStorage
export function loadPanel(overrides = {}) {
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
    ...overrides,
  });
  vm.runInContext(script, context);
  return { context, getElementById };
}

function inlineStyles(page) {
  if (!page.includes(STYLESHEET_LINK)) throw new Error('index.html has no panel.css link');
  const styles = fs.readFileSync(PANEL_CSS, 'utf8');
  // A replacement function, because "$" in the styles is special in a replacement string
  return page.replace(STYLESHEET_LINK, () => `<style>\n${styles}</style>`);
}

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

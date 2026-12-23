// Runs the panel script, joined by tools/panel_bundle.py from components/web_server/web/js, on a fake DOM.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import vm from 'node:vm';

const INDEX_HTML = new URL('../components/web_server/web/index.html', import.meta.url);
const PANEL_CSS = new URL('../components/web_server/web/panel.css', import.meta.url);
const PANEL_BUNDLE = new URL('./panel_bundle.py', import.meta.url);
const STYLESHEET_LINK = '<link rel="stylesheet" href="panel.css">';
const SCRIPT_TAG = '<script src="app.js"></script>';

const script = bundleScripts();

// The page with its styles and script inline, so a test can open it without a server
export const html = inlineScript(inlineStyles(fs.readFileSync(INDEX_HTML, 'utf8')));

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
    AbortController,
    ...overrides,
  });
  vm.runInContext(script, context);
  return { context, getElementById };
}

function bundleScripts() {
  const bundle = spawnSync('python3', [fileURLToPath(PANEL_BUNDLE)], { encoding: 'utf8' });
  if (bundle.error) throw bundle.error;
  if (bundle.status !== 0) throw new Error(bundle.stderr);
  return bundle.stdout;
}

function inlineStyles(page) {
  if (!page.includes(STYLESHEET_LINK)) throw new Error('index.html has no panel.css link');
  const styles = fs.readFileSync(PANEL_CSS, 'utf8');
  // A replacement function, because "$" in the styles is special in a replacement string
  return page.replace(STYLESHEET_LINK, () => `<style>\n${styles}</style>`);
}

function inlineScript(page) {
  if (!page.includes(SCRIPT_TAG)) throw new Error('index.html has no app.js script tag');
  // A replacement function for the same reason as in inlineStyles
  return page.replace(SCRIPT_TAG, () => `<script>\n${script}</script>`);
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
    open: false,
    disabled: false,
    appendChild() {},
    addEventListener() {},
  };
  element.classList = { add() {}, remove() {}, toggle() {} };
  return element;
}

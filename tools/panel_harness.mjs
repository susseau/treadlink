// Runs the panel script of components/web_server/web/index.html on a fake DOM.
import fs from 'node:fs';
import vm from 'node:vm';

const INDEX_HTML = new URL('../components/web_server/web/index.html', import.meta.url);

export const html = fs.readFileSync(INDEX_HTML, 'utf8');
const script = html.match(/<script>([\s\S]*)<\/script>/)[1];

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

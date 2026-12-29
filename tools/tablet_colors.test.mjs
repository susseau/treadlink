// Tests that the tablet page (HTML, CSS, JS outside vendor/) takes its colors from theme.css only, and
// that both themes there define the same colors. Temporary directories are removed after each sample.
// Run: node --test tools/tablet_colors.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { mkdir, mkdtemp, readdir, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { dirname, extname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const TABLET_DIR = fileURLToPath(new URL('../components/web_server/web/tablet', import.meta.url));
const THEME_FILE = 'theme.css';
const COLOR_FINDERS = { '.css': colorsInCss, '.html': colorsInHtml, '.js': colorsInScript };

const COLOR_NAMES = `
  aliceblue antiquewhite aqua aquamarine azure beige bisque black blanchedalmond blue blueviolet brown
  burlywood cadetblue chartreuse chocolate coral cornflowerblue cornsilk crimson cyan darkblue darkcyan
  darkgoldenrod darkgray darkgreen darkgrey darkkhaki darkmagenta darkolivegreen darkorange darkorchid
  darkred darksalmon darkseagreen darkslateblue darkslategray darkslategrey darkturquoise darkviolet
  deeppink deepskyblue dimgray dimgrey dodgerblue firebrick floralwhite forestgreen fuchsia gainsboro
  ghostwhite gold goldenrod gray green greenyellow grey honeydew hotpink indianred indigo ivory khaki
  lavender lavenderblush lawngreen lemonchiffon lightblue lightcoral lightcyan lightgoldenrodyellow
  lightgray lightgreen lightgrey lightpink lightsalmon lightseagreen lightskyblue lightslategray
  lightslategrey lightsteelblue lightyellow lime limegreen linen magenta maroon mediumaquamarine
  mediumblue mediumorchid mediumpurple mediumseagreen mediumslateblue mediumspringgreen mediumturquoise
  mediumvioletred midnightblue mintcream mistyrose moccasin navajowhite navy oldlace olive olivedrab
  orange orangered orchid palegoldenrod palegreen paleturquoise palevioletred papayawhip peachpuff peru
  pink plum powderblue purple rebeccapurple red rosybrown royalblue saddlebrown salmon sandybrown
  seagreen seashell sienna silver skyblue slateblue slategray slategrey snow springgreen steelblue tan
  teal thistle tomato turquoise violet wheat white whitesmoke yellow yellowgreen
`.trim().split(/\s+/);
const COLOR_NAME = new RegExp(`(?<![\\w-])(?:${COLOR_NAMES.join('|')})(?![\\w-])`, 'gi');
// The lookbehind for & skips HTML entities such as &#123;
const HEX_COLOR = /(?<!&)#(?:[\da-f]{8}|[\da-f]{6}|[\da-f]{3,4})(?![\w-])/gi;
const COLOR_FUNCTION = /(?<![\w-])(?:rgba?|hsla?|hwb|lab|lch|oklab|oklch|color)\(/gi;

const CSS_WITHOUT_COLORS =
  /\/\*[\s\S]*?\*\/|"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*'|url\([^)"']*\)/gi;
const HTML_COMMENT = /<!--[\s\S]*?-->/g;
const STYLE_OR_SCRIPT = /(<(style|script)\b[^>]*>)([\s\S]*?)<\/\2>/gi;
// Expressions in templates are masked with _, so a component's tag starts with it
const HTML_TAG = /<[a-z_](?:"[^"]*"|'[^']*'|[^"'>])*>/gi;
const HTML_ATTRIBUTE = /([^\s=>"'/]+)\s*=\s*("[^"]*"|'[^']*'|[^\s"'>]+)/g;
const SCRIPT_TOKEN =
  /\/\/.*|\/\*[\s\S]*?\*\/|'(?:\\[\s\S]|[^'\\\n])*'|"(?:\\[\s\S]|[^"\\\n])*"|[\s\S]/y;
const ENDS_WITH_HTML_TAG = /(?<![\w$.])html\s*$/;
const ENDS_WITH_STYLE_ASSIGNMENT = /\.style\.\w+\s*=\s*$/;

test('strona tabletu bierze kolory z theme.css', async () => {
  assert.deepEqual(await findHardcodedColors(TABLET_DIR), []);
});

test('kolor wpisany na sztywno jest zgłoszony', async () => {
  const samples = [
    ['x.css', 'a { color: #fff; }'],
    ['x.css', 'a { border: 1px solid #A1B2C3; }'],
    ['x.css', 'a { background: rgb(1,2,3); }'],
    ['x.css', 'a { color: hsl(1 2% 3%); }'],
    ['x.css', 'a { color: oklch(60% .2 30); }'],
    ['x.css', 'a { color: white; }'],
    ['x.html', '<svg fill="white"></svg>'],
    ['x.html', '<p style="color: red">a</p>'],
    ['x.html', '<p style="color: oklch(60% .2 30)">a</p>'],
    ['js/x.js', 'html`<path fill="#123456" />`;'],
    ['js/x.js', "element.style.color = 'red';"],
    ['js/x.js', "element.style.color = 'rgb(1,2,3)';"],
    ['js/x.js', 'html`<path fill="white" />`;'],
    ['js/x.js', "element.style.border = '1px solid red';"],
    ['js/x.js', "element.style.border = '1px solid #fff';"],
    ['js/x.js', "element.style.border = '1px solid rgb(1,2,3)';"],
    ['x.html', '<style>a { color: red; }</style>'],
    ['x.html', "<script>element.style.color = 'red';</script>"],
  ];
  for (const [path, secondLine] of samples) {
    const found = await findColorsInSample(path, secondLine);
    assert.deepEqual(found, [{ path, line: 2 }], `${path}: ${secondLine}`);
  }
});

test('dozwolony zapis przechodzi', async () => {
  const samples = [
    ['x.css', '#fff { color: var(--ink); }'],
    ['x.css', 'a { color: currentColor; fill: none; }'],
    ['x.css', 'a { background: transparent; }'],
    ['x.html', '<p>red and white</p>'],
    ['js/x.js', 'html`<path fill="none" stroke="currentColor" />`;'],
    ['js/x.js', "const red = 'red and white';"],
    ['x.html', "<script>const red = 'red and white';</script>"],
  ];
  for (const [path, secondLine] of samples) {
    assert.deepEqual(await findColorsInSample(path, secondLine), [], `${path}: ${secondLine}`);
  }
});

test('theme.css i vendor są pominięte', async () => {
  const root = await fixture({
    'theme.css': 'a { color: #fff; }',
    'vendor/x.js': "element.style.color = 'red';",
  });
  try {
    assert.deepEqual(await findHardcodedColors(root), []);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

test('oba motywy mają te same kolory', async () => {
  const expected = [
    'bg', 'surface', 'line', 'ink', 'muted', 'target', 'targetSoft', 'targetInk', 'live', 'warn',
  ].sort();
  const css = await readFile(join(TABLET_DIR, THEME_FILE), 'utf8');
  assert.deepEqual(variableNames(css, ':root').sort(), expected);
  assert.deepEqual(variableNames(css, '[data-theme="dark"]').sort(), expected);
});

async function findColorsInSample(path, secondLine) {
  const root = await fixture({ [path]: `\n${secondLine}\n` });
  try {
    return await findHardcodedColors(root);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
}

async function fixture(files) {
  const root = await mkdtemp(join(tmpdir(), 'tablet-colors-'));
  for (const [path, content] of Object.entries(files)) {
    await mkdir(dirname(join(root, path)), { recursive: true });
    await writeFile(join(root, path), content);
  }
  return root;
}

function variableNames(css, selector) {
  const start = css.indexOf(`${selector} {`);
  assert.notEqual(start, -1, `${THEME_FILE} has no ${selector} block`);
  const block = css.slice(start, css.indexOf('}', start));
  return [...block.matchAll(/--([\w-]+)\s*:/g)].map(([, name]) => name);
}

async function findHardcodedColors(root) {
  const found = [];
  for (const path of await listCheckedFiles(root)) {
    const content = await readFile(join(root, path), 'utf8');
    const offsets = COLOR_FINDERS[extname(path)](content);
    found.push(...lineNumbers(content, offsets).map((line) => ({ path, line })));
  }
  return found;
}

async function listCheckedFiles(root, directory = '') {
  const paths = [];
  for (const entry of await readdir(join(root, directory), { withFileTypes: true })) {
    const path = join(directory, entry.name);
    if (entry.isDirectory()) {
      if (entry.name !== 'vendor') paths.push(...await listCheckedFiles(root, path));
    } else if (path !== THEME_FILE && extname(path) in COLOR_FINDERS) {
      paths.push(path);
    }
  }
  return paths;
}

function lineNumbers(content, offsets) {
  const lines = offsets.map((offset) => content.slice(0, offset).split('\n').length);
  return [...new Set(lines)].sort((first, second) => first - second);
}

// The functions from here on return the offsets of the colors found in the given text

function colorsInCss(css) {
  const visible = css.replace(CSS_WITHOUT_COLORS, (match) => mask(match, ' '));
  return [...visible.matchAll(/([^{};]*)([{};]|$)/g)].flatMap((match) => {
    const [, statement, end] = match;
    const colon = statement.indexOf(':');
    const isDeclaration = end !== '{' && colon !== -1;
    if (!isDeclaration) return [];
    return shift(colorsInValue(statement.slice(colon + 1)), match.index + colon + 1);
  });
}

function colorsInHtml(source) {
  const html = source.replace(HTML_COMMENT, (match) => mask(match, ' '));
  const embedded = [...html.matchAll(STYLE_OR_SCRIPT)].flatMap((match) => {
    const [, openingTag, element, content] = match;
    const findColors = element.toLowerCase() === 'style' ? colorsInCss : colorsInScript;
    return shift(findColors(content), match.index + openingTag.length);
  });
  const markup = html.replace(STYLE_OR_SCRIPT, (match) => mask(match, ' '));
  const inTags = [...markup.matchAll(HTML_TAG)]
    .flatMap((match) => shift(colorsInTag(match[0]), match.index));
  return [...embedded, ...inTags];
}

function colorsInTag(tag) {
  return [...tag.matchAll(HTML_ATTRIBUTE)].flatMap((match) => {
    const [attribute, name, quotedValue] = match;
    const value = quotedValue.replace(/^["']|["']$/g, ' ');
    const findColors = name.toLowerCase() === 'style' ? colorsInCss : colorsInAttribute;
    return shift(findColors(value), match.index + attribute.length - quotedValue.length);
  });
}

function colorsInScript(script) {
  const literals = [];
  collectLiterals(script, 0, literals);
  return literals.flatMap(({ start, text }) => {
    // The character before the literal's text is its opening quote
    const codeBefore = script.slice(0, start - 1);
    return shift(colorsInLiteral(text, codeBefore), start);
  });
}

function colorsInLiteral(text, codeBefore) {
  if (ENDS_WITH_HTML_TAG.test(codeBefore)) return colorsInHtml(text);
  if (ENDS_WITH_STYLE_ASSIGNMENT.test(codeBefore)) return colorsInValue(text);
  return [...colorsInAttribute(text), ...colorsInCss(text)];
}

// Such a text can be an ordinary sentence, so a color name counts only when it is the whole text
function colorsInAttribute(text) {
  const isColorName = COLOR_NAMES.includes(text.trim().toLowerCase());
  return isColorName ? [text.search(/\S/)] : colorNotations(text);
}

function colorsInValue(value) {
  return [...colorNotations(value), ...offsetsOf(COLOR_NAME, value)];
}

function colorNotations(text) {
  return [...offsetsOf(HEX_COLOR, text), ...offsetsOf(COLOR_FUNCTION, text)];
}

function offsetsOf(pattern, text) {
  return [...text.matchAll(pattern)].map(({ index }) => index);
}

function shift(offsets, distance) {
  return offsets.map((offset) => offset + distance);
}

// Keeps the length and the lines, so offsets in the masked text are valid in the original one
function mask(text, character) {
  return text.replace(/[^\n]/g, character);
}

// Appends the strings and templates of the code from start to the brace that closes it, or to the end
// of the script. Returns the offset of that brace.
function collectLiterals(script, start, literals) {
  let openBraces = 0;
  let offset = start;
  while (offset < script.length) {
    SCRIPT_TOKEN.lastIndex = offset;
    const [token] = SCRIPT_TOKEN.exec(script);
    if (token === '}' && openBraces === 0) return offset;

    if (token === '{') openBraces += 1;
    if (token === '}') openBraces -= 1;
    if (/^["']./.test(token)) literals.push({ start: offset + 1, text: token.slice(1, -1) });
    offset = token === '`' ? collectTemplate(script, offset + 1, literals) : offset + token.length;
  }
  return offset;
}

// Appends the template whose text begins at start, with its expressions masked, and the literals inside
// those expressions. Returns the offset after the closing backtick.
function collectTemplate(script, start, literals) {
  let text = '';
  while (start + text.length < script.length) {
    const offset = start + text.length;
    if (script[offset] === '`') break;

    if (script.startsWith('${', offset)) {
      const end = collectLiterals(script, offset + 2, literals);
      text += mask(script.slice(offset, end + 1), '_');
    } else {
      text += script.slice(offset, offset + (script[offset] === '\\' ? 2 : 1));
    }
  }
  literals.push({ start, text });
  return start + text.length + 1;
}

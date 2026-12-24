// Tests that no panel file (HTML, CSS, JS outside vendor/) exceeds 500 lines.
// Temporary directories are removed after each test. Run: node --test tools/panel_size.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { mkdir, mkdtemp, readdir, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { dirname, extname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const LINE_LIMIT = 500;
const CHECKED_EXTENSIONS = ['.html', '.css', '.js'];
const PANEL_PATH = 'components/web_server/web';

test('panel files stay within 500 lines', async () => {
  const root = fileURLToPath(new URL(`../${PANEL_PATH}`, import.meta.url));
  const messages = (await findOversizedFiles(root))
    .map(({ path, lines }) => `${PANEL_PATH}/${path} has ${lines} lines, the limit is ${LINE_LIMIT}`);
  assert.equal(messages.length, 0, messages.join('\n'));
});

test('a file of 501 lines is reported', async () => {
  const root = await fixture('js/big.js', 'line\n'.repeat(501));
  try {
    assert.deepEqual(await findOversizedFiles(root), [{ path: 'js/big.js', lines: 501 }]);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

test('a 501-line file without a trailing newline is reported', async () => {
  const root = await fixture('js/big.js', 'line\n'.repeat(500) + 'line');
  try {
    assert.deepEqual(await findOversizedFiles(root), [{ path: 'js/big.js', lines: 501 }]);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

test('a file of 500 lines passes', async () => {
  const root = await fixture('page.html', 'line\n'.repeat(500));
  try {
    assert.deepEqual(await findOversizedFiles(root), []);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

test('vendor files are skipped', async () => {
  const root = await fixture('vendor/lib.js', 'line\n'.repeat(501));
  try {
    assert.deepEqual(await findOversizedFiles(root), []);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

test('nested vendor files are skipped', async () => {
  const root = await fixture('js/vendor/lib.js', 'line\n'.repeat(501));
  try {
    assert.deepEqual(await findOversizedFiles(root), []);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

test('other file types are skipped', async () => {
  const root = await fixture('icon.svg', 'line\n'.repeat(501));
  try {
    assert.deepEqual(await findOversizedFiles(root), []);
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});

async function findOversizedFiles(root) {
  const oversized = [];
  for (const path of await listPanelFiles(root)) {
    const lines = countLines(await readFile(join(root, path), 'utf8'));
    if (lines > LINE_LIMIT) oversized.push({ path, lines });
  }
  return oversized;
}

async function listPanelFiles(root, directory = '') {
  const paths = [];
  for (const entry of await readdir(join(root, directory), { withFileTypes: true })) {
    const path = join(directory, entry.name);
    if (entry.isDirectory()) {
      if (entry.name !== 'vendor') paths.push(...await listPanelFiles(root, path));
    } else if (CHECKED_EXTENSIONS.includes(extname(entry.name))) {
      paths.push(path);
    }
  }
  return paths;
}

function countLines(text) {
  const newlines = text.split('\n').length - 1;
  return text.endsWith('\n') ? newlines : newlines + 1;
}

async function fixture(path, content) {
  const root = await mkdtemp(join(tmpdir(), 'panel-size-'));
  await mkdir(dirname(join(root, path)), { recursive: true });
  await writeFile(join(root, path), content);
  return root;
}

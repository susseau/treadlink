// Runs a page in a headless Chrome for the tests in tools/ (CHROME_BIN replaces google-chrome).
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';

export const CHROME = process.env.CHROME_BIN || 'google-chrome';
export const HEADLESS_ARGUMENTS = ['--headless', '--no-sandbox', '--disable-gpu'];
const CHROME_TIMEOUT_MS = 60_000;

const execFileAsync = promisify(execFile);

// Returns the DOM after the page's scripts ran for virtualTimeMs of Chrome's virtual time
export async function dumpDom(url, userDataDir, { virtualTimeMs = 3000, prefersDark = false } = {}) {
  const chromeArguments = [
    ...HEADLESS_ARGUMENTS,
    `--virtual-time-budget=${virtualTimeMs}`,
    ...(prefersDark ? ['--blink-settings=preferredColorScheme=0'] : []),
    '--dump-dom',
    `--user-data-dir=${userDataDir}`,
    url,
  ];
  try {
    const { stdout } = await execFileAsync(CHROME, chromeArguments, {
      encoding: 'utf8',
      timeout: CHROME_TIMEOUT_MS,
      killSignal: 'SIGKILL',
    });
    return stdout;
  } catch (error) {
    throw new Error(failureMessage(error), { cause: error });
  }
}

function failureMessage(error) {
  if (typeof error.code === 'number') {
    return `${CHROME} exited with ${error.code}: ${error.stderr}`;
  }
  // Node reports a timeout only as a killed process, without the reason in the message
  if (error.killed && !error.code) {
    return `${CHROME} did not finish within ${CHROME_TIMEOUT_MS} ms`;
  }
  return `${CHROME} failed, set CHROME_BIN to a Chrome program: ${error.message}`;
}

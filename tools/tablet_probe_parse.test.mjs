// Tests the Treadmill Data decoder of the tablet probe pages, tools/tablet-probe/ftms-parse.js.
// Run: node --test tools/tablet_probe_parse.test.mjs
// Cleanup: none needed, the decoder is a pure function.
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
import test from 'node:test';

const { parseTreadmill } = createRequire(import.meta.url)('./tablet-probe/ftms-parse.js');

const packet = bytes => new DataView(new Uint8Array(bytes).buffer);

// Flags 0x058c: distance, incline, energy, heart rate, elapsed time; speed present (bit 0 clear)
const FULL = [0x8c, 0x05, 0x2c, 0x01, 0xa4, 0x01, 0x00, 0x0a, 0x00, 0x00, 0x00,
  0x10, 0x00, 0xff, 0xff, 0xff, 0x48, 0x12, 0x00];

test('full packet decodes every field', () => {
  assert.deepEqual(parseTreadmill(packet(FULL)),
    { flags: '0x58c', speed: 3, dist: 420, incl: 1, ramp: 0, kcal: 16, hr: 72, time: 18 });
});

test('three byte distance uses the high byte', () => {
  assert.equal(parseTreadmill(packet([0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01])).dist, 65537);
});

test('negative incline is signed', () => {
  assert.equal(parseTreadmill(packet([0x08, 0x00, 0x00, 0x00, 0xf1, 0xff, 0x00, 0x00])).incl, -1.5);
});

test('More Data bit means no speed field', () => {
  const parsed = parseTreadmill(packet([0x01, 0x04, 0x12, 0x00]));
  assert.equal(parsed.speed, undefined);
  assert.equal(parsed.time, 18);
});

test('packet cut before elapsed time keeps the earlier fields', () => {
  const parsed = parseTreadmill(packet(FULL.slice(0, -2)));
  assert.equal(parsed.truncated, true);
  assert.equal(parsed.hr, 72);
  assert.equal(parsed.time, undefined);
});

test('packet shorter than the flags is only truncated', () => {
  assert.deepEqual(parseTreadmill(packet([0x8c])), { truncated: true });
});
